//
//  SuiteEditor.cpp
//  kathos-suite
//
//  Owns the suite's window and one editor per shown panel: the same editors the
//  analyzers' own plugins have, each in its pane. A panel's editor exists
//  only while the panel is shown, so a hidden one costs nothing. Every
//  panel's right-click menu gets the Panels submenu, which shows and hides
//  panels (as the General settings page does) and resets the arrangement,
//  Suite Presets (the arrangement and every panel's settings) and Suite Theme
//  (one theme for every panel). The panel's own Presets item is renamed after
//  the panel ("Analyzer Presets") to tell the two apart.
//

#include "SuiteEditor.h"

#include "CompassEditor.h"
#include "MeterEditor.h"
#include "ScopeEditor.h"
#include "SpectrogramEditor.h"
#include "SpectrumEditor.h"
#include "SuitePlugin.h"
#include "TunerEditor.h"
#include "WaveformEditor.h"

#include <kathos/render/PresetMenu.h>
#include <kathos/render/SuiteShell.h>
#include <kathos/suite/SuiteTheme.h>

#include <algorithm>
#include <array>
#include <functional>
#include <memory>
#include <utility>

namespace {

using namespace kathos::suite;
using kathos::ui::Menu;
using kathos::ui::Size;

struct PanelInfo {
    int id;
    const char* name;
    const char* about;
};

// As the Panels menu and the General settings page list them.
constexpr std::array<PanelInfo, kPanelCount> kPanelInfos{{
    {PanelSpectrum, "Analyzer", "The spectrum, as a curve or bars"},
    {PanelScope, "Vectorscope", "The stereo image, and what suffers in mono"},
    {PanelSpectrogram, "Spectrogram", "Frequency over time, level as color"},
    {PanelMeter, "Meter", "Peak, RMS and loudness, measured only while shown"},
    {PanelTuner, "Tuner", "The pitch of one note, and how it moved"},
    {PanelCompass, "Compass", "The notes of a chord or a whole mix on a wheel"},
    {PanelWaveform, "Waveform", "The wave itself, scrolling, in one color or by frequency"},
}};

const char* panelName(int panel) {
    for (const PanelInfo& p : kPanelInfos) {
        if (p.id == panel) return p.name;
    }
    return "Panel";
}

uint32_t points(double length) { return static_cast<uint32_t>(std::max(0.0, length)); }

class SuiteEditor final : public kathos::Editor, private kathos::ui::SuiteClient {
public:
    SuiteEditor(SuitePlugin& plugin, uint32_t width, uint32_t height)
        : _plugin(plugin),
          _shell(static_cast<kathos::ui::SuiteClient&>(*this), {static_cast<double>(width), static_cast<double>(height)},
                 {"Suite", SuitePlugin::descriptor.version, SuitePlugin::descriptor.description, SuitePlugin::descriptor.url}) {
        // The tuner and the compass share one reference (A4).
        _plugin.tuner().onEdited = [this] { shareReference(PanelTuner); };
        _plugin.compass().onEdited = [this] { shareReference(PanelCompass); };
        showLayout();
    }

    ~SuiteEditor() override {
        _plugin.tuner().onEdited = nullptr;
        _plugin.compass().onEdited = nullptr;
        for (auto& panel : _panels) panel.reset();
    }

    bool attach(void* parent) override {
        if (!_shell.attach(parent)) return false;
        // Where there was no pane to be in before the window.
        for (int panel : _plugin.layout().panels()) attachPanel(panel);
        return true;
    }

    void setSize(double width, double height) override { _shell.setSize({width, height}); }

    void setScale(double scale) override { _shell.setScale(scale); }

    void* view() const override { return _shell.view(); }
    void* settingsWindow() override { return _shell.settingsWindow(); }

    std::vector<kathos::EditorPanel> panels() const override {
        std::vector<kathos::EditorPanel> out;
        for (const PanelInfo& p : kPanelInfos) out.push_back({p.name, p.about, _plugin.layout().contains(p.id)});
        return out;
    }

    void showPanel(size_t index, bool shown) override {
        if (index >= kPanelInfos.size()) return;
        _shell.later([this, id = kPanelInfos[index].id, shown] {
            Layout next = _plugin.layout();
            if (shown ? next.show(id, _shell.size().w, _shell.size().h) : next.remove(id)) editLayout(next);
            else _plugin.reloadAppSettings();   // the checkbox shows what is
        });
    }

    // The suite's own About, in the spectrum's colour as the theme has it.
    void showAbout() override {
        const auto& spectrum = _plugin.spectrum().settings();
        _shell.showAbout(spectrum.light.bar, spectrum.dark.bar);
    }

    void setVisible(bool visible) override {
        _shell.setVisible(visible);
        for (auto& panel : _panels) {
            if (panel) panel->setVisible(visible);
        }
    }

    void settingsChanged() override {
        showLayout();
        for (auto& panel : _panels) {
            if (panel) panel->settingsChanged();
        }
    }

private:
    // A panel's reference changed: the other panel takes it, and its open
    // editor shows it. Its own edit comes back here and finds them equal.
    void shareReference(int from) {
        auto tuner = _plugin.tuner().settings();
        auto compass = _plugin.compass().settings();
        if (tuner.referenceTenths == compass.referenceTenths) return;
        if (from == PanelTuner) {
            compass.referenceTenths = tuner.referenceTenths;
            _plugin.compass().setSettings(compass);
            if (_panels[PanelCompass]) _panels[PanelCompass]->settingsChanged();
        } else {
            tuner.referenceTenths = compass.referenceTenths;
            _plugin.tuner().setSettings(tuner);
            if (_panels[PanelTuner]) _panels[PanelTuner]->settingsChanged();
        }
    }

    std::unique_ptr<kathos::Editor> makePanel(int panel, uint32_t width, uint32_t height) {
        switch (panel) {
            case PanelSpectrum: return makeSpectrumEditor(_plugin.spectrum(), width, height);
            case PanelScope: return makeScopeEditor(_plugin.scope(), width, height);
            case PanelSpectrogram: return makeSpectrogramEditor(_plugin.spectrogram(), width, height);
            case PanelTuner: return makeTunerEditor(_plugin.tuner(), width, height);
            case PanelCompass: return makeCompassEditor(_plugin.compass(), width, height);
            case PanelWaveform: return makeWaveformEditor(_plugin.waveform(), width, height);
            default: return makeMeterEditor(_plugin.meter(), _plugin.meterMeasurement(), width, height);
        }
    }

    void editLayout(const Layout& layout) override {
        _plugin.setLayout(layout);
        showLayout();
    }

    bool requestResize(Size size) override { return _plugin.requestEditorResize(points(size.w), points(size.h)); }

    // Show the plugin's arrangement: editors of hidden panels go, the shell
    // places the panes, panels that are new get their editor.
    void showLayout() {
        const Layout& layout = _plugin.layout();
        bool changed = false;   // not merely moved or resized
        for (int panel = 0; panel < kPanelCount; ++panel) {
            if (layout.contains(panel) == (_panels[panel] != nullptr)) continue;
            changed = true;
            _panels[panel].reset();
        }
        _shell.setLayout(layout);

        for (int panel : layout.panels()) {
            if (_panels[panel]) continue;
            const Size size = _shell.paneSize(panel);
            _panels[panel] = makePanel(panel, points(size.w), points(size.h));
            _shell.addPanel(panel, panelName(panel), *_panels[panel]->shell());
            _attached[panel] = false;
            attachPanel(panel);
        }
        if (changed) _plugin.reloadAppSettings();
    }

    void attachPanel(int panel) {
        if (!_attached[panel]) _attached[panel] = _panels[panel]->attach(_shell.pane(panel));
    }

    // --- Menus ---
    //
    // What they do can replace every panel's editor, the one whose menu is open
    // too, so it waits until the menu is done.

    Menu suiteItems(std::shared_ptr<kathos::ui::PresetDialogs> dialogs) override {
        return {
            kathos::ui::menuLine(),
            kathos::ui::submenu("Panels", panelsMenu()),
            kathos::ui::submenu("Suite Presets", presetsMenu(std::move(dialogs))),
            kathos::ui::submenu("Suite Theme", themesMenu()),
        };
    }

    void editLater(const Layout& layout) {
        _shell.later([this, layout] { editLayout(layout); });
    }

    Menu panelsMenu() {
        const Layout layout = _plugin.layout();
        const Size size = _shell.size();
        Menu menu;
        for (const PanelInfo& p : kPanelInfos) {
            const bool shown = layout.contains(p.id);
            menu.push_back({p.name,
                            [this, layout, size, shown, id = p.id] {
                                Layout next = layout;
                                if (shown ? next.remove(id) : next.show(id, size.w, size.h)) editLater(next);
                            },
                            shown,
                            // The last panel stays.
                            !shown || layout.count() > 1});
        }
        menu.push_back(kathos::ui::menuLine());
        menu.push_back({"Reset Layout", [this] { editLater(_plugin.defaultLayout()); }});
        return menu;
    }

    Menu presetsMenu(std::shared_ptr<kathos::ui::PresetDialogs> dialogs) {
        kathos::ui::PresetSource source{SuitePlugin::factoryPresets(), _plugin.presets(), {}, {}};
        source.currentText = [plugin = &_plugin] { return plugin->setup(); };
        source.apply = [this](const std::string& text) {
            _shell.later([this, text] {
                const Size room = _shell.screenRoom();
                _plugin.applySetup(text, points(room.w), points(room.h));
                settingsChanged();
            });
        };
        return kathos::ui::presetMenu(source, std::move(dialogs));
    }

    Menu themesMenu() {
        Menu menu;
        const int current = _plugin.theme();
        for (int index : kThemeMenuOrder) {
            if (index == 0) continue;   // Custom: each panel's own colours
            menu.push_back({themeName(index),
                            [this, index] {
                                _shell.later([this, index] {
                                    _plugin.applyTheme(index);
                                    settingsChanged();
                                });
                            },
                            index == current});
            // The phosphors first, then the rest.
            if (index == kThemeMenuOrder[4]) menu.push_back(kathos::ui::menuLine());
        }
        return menu;
    }

    SuitePlugin& _plugin;
    kathos::ui::SuiteShell _shell;
    std::array<std::unique_ptr<kathos::Editor>, kPanelCount> _panels;
    std::array<bool, kPanelCount> _attached{};
};

} // namespace

std::unique_ptr<kathos::Editor> makeSuiteEditor(SuitePlugin& plugin, uint32_t width, uint32_t height) {
    return std::make_unique<SuiteEditor>(plugin, width, height);
}
