//
//  SuiteEditor.mm
//  kathos-suite
//
//  Owns the suite view and one editor per shown panel: the same editors the
//  analyzers' own plugins have, each in its pane. A panel's editor exists
//  only while the panel is shown, so a hidden one costs nothing. Every
//  panel's right-click menu gets the Panels submenu, which shows and hides
//  panels (as the General settings page does) and resets the arrangement,
//  Suite Presets (the arrangement and every panel's settings) and Suite Theme
//  (one theme for every panel). The panel's own Presets item is renamed after
//  the panel ("Spectrum Presets") to tell the two apart.
//

#include "SuiteEditor.h"

#include "CompassEditor.h"
#include "MeterEditor.h"
#include "ScopeEditor.h"
#include "SpectrogramEditor.h"
#include "SpectrumEditor.h"
#include "SuitePlugin.h"
#include "TunerEditor.h"

#import <kathos/render/EditorRootView.h>
#import <kathos/render/Menus.h>
#import <kathos/render/SuiteView.h>

#include <kathos/suite/SuiteTheme.h>

#include <algorithm>
#include <array>
#include <functional>
#include <memory>

namespace {

using namespace kathos::suite;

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
}};

const char* panelName(int panel) {
    for (const PanelInfo& p : kPanelInfos) {
        if (p.id == panel) return p.name;
    }
    return "Panel";
}

uint32_t points(CGFloat length) {
    return static_cast<uint32_t>(std::max<CGFloat>(0.0, length));
}

class SuiteEditor final : public kathos::Editor {
public:
    SuiteEditor(SuitePlugin& plugin, uint32_t width, uint32_t height) : _plugin(plugin) {
        _view = [[KathosSuiteView alloc] initWithFrame:NSMakeRect(0, 0, width, height)];
        // One settings window for every panel, a tab each.
        _settings = [[KathosSettingsWindow alloc] initWithTitle:@"Kathos Suite Settings"];

        SuiteEditor* editor = this;
        _view.onLayoutEdit = ^(const Layout& layout) { editor->editLayout(layout); };
        _view.requestResize = ^BOOL(NSSize size) {
            return editor->_plugin.requestEditorResize(points(size.width), points(size.height));
        };
        // The tuner and the compass share one reference (A4).
        _plugin.tuner().onEdited = [editor] { editor->shareReference(PanelTuner); };
        _plugin.compass().onEdited = [editor] { editor->shareReference(PanelCompass); };

        showLayout();
    }

    ~SuiteEditor() override {
        // An edit still waiting for its turn finds nobody.
        _view.onLayoutEdit = nil;
        _plugin.tuner().onEdited = nullptr;
        _plugin.compass().onEdited = nullptr;
        for (auto& panel : _panels) panel.reset();
        [_settings close];
        _settings = nil;
        [_view removeFromSuperview];
        _view = nil;
    }

    bool attach(void* parent) override {
        NSView* parentView = (__bridge NSView*)parent;
        if (parentView == nil) return false;
        [parentView addSubview:_view];
        return true;
    }

    void setSize(uint32_t width, uint32_t height) override {
        [_view setFrameSize:NSMakeSize(width, height)];
    }

    void* view() const override { return (__bridge void*)_view; }

    void* settingsWindow() override { return (__bridge void*)_settings; }

    std::vector<kathos::EditorPanel> panels() const override {
        std::vector<kathos::EditorPanel> out;
        for (const PanelInfo& p : kPanelInfos) out.push_back({p.name, p.about, _plugin.layout().contains(p.id)});
        return out;
    }

    void showPanel(size_t index, bool shown) override {
        if (index >= kPanelInfos.size()) return;
        later(_self, [id = kPanelInfos[index].id, shown](SuiteEditor& editor) {
            Layout next = editor._plugin.layout();
            const NSSize size = editor._view.bounds.size;
            if (shown ? next.show(id, size.width, size.height) : next.remove(id)) editor.editLayout(next);
            else editor._plugin.reloadAppSettings();   // the checkbox shows what is
        });
    }

    // The suite's own About, in the spectrum's colour as the theme has it.
    void showAbout() override {
        const auto& spectrum = _plugin.spectrum().settings();
        kathos::ui::AboutInfo info;
        info.name = SuitePlugin::descriptor.name;
        info.version = SuitePlugin::descriptor.version;
        info.description = SuitePlugin::descriptor.description;
        info.url = SuitePlugin::descriptor.url;
        info.lightColor = spectrum.light.bar;
        info.darkColor = spectrum.dark.bar;
        kathos::ui::showAbout(info, _view);
    }

    void setVisible(bool visible) override {
        _view.hidden = !visible;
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
            default: return makeMeterEditor(_plugin.meter(), _plugin.meterMeasurement(), width, height);
        }
    }

    void editLayout(const Layout& layout) {
        _plugin.setLayout(layout);
        showLayout();
    }

    // Show the plugin's arrangement: editors of hidden panels go, the view
    // places the panes, panels that are new get their editor.
    void showLayout() {
        const Layout& layout = _plugin.layout();
        bool changed = false;   // not merely moved or resized
        for (int panel = 0; panel < kPanelCount; ++panel) {
            if (layout.contains(panel) == (_panels[panel] != nullptr)) continue;
            changed = true;
            _panels[panel].reset();
        }
        [_view setLayout:layout];

        SuiteEditor* editor = this;
        for (int panel : layout.panels()) {
            if (_panels[panel]) continue;
            NSView* pane = [_view paneForPanel:panel];
            _panels[panel] = makePanel(panel, points(pane.bounds.size.width), points(pane.bounds.size.height));

            // In a pane, the editor has no grip of its own, shows its
            // settings in the suite's settings window and can be moved and
            // hidden. Tabs are in the order of the Panels menu.
            KathosEditorRootView* root = (__bridge KathosEditorRootView*)_panels[panel]->view();
            root.requestResize = nil;
            [root useSettingsWindow:_settings order:panel];
            root.toolbarAccessories = [_view toolbarItemsForPanel:panel];
            // After the items the panel adds itself.
            void (^own)(NSMenu*) = root.extendMenu;
            __weak KathosEditorRootView* weakRoot = root;
            NSString* presetsTitle = [NSString stringWithFormat:@"%s Presets", panelName(panel)];
            root.extendMenu = ^(NSMenu* menu) {
                if (own) own(menu);
                // The panel's own presets, apart from the suite's.
                [menu itemWithTitle:@"Presets"].title = presetsTitle;
                editor->addPanelsMenu(menu);
                editor->addSuiteMenus(menu, weakRoot.dialogAnchor);
            };
            _panels[panel]->attach((__bridge void*)pane);
        }
        if (changed) _plugin.reloadAppSettings();
    }

    void addPanelsMenu(NSMenu* menu) {
        const Layout layout = _plugin.layout();
        const NSSize size = _view.bounds.size;
        // The handlers run while the menu's panel may be on its way out:
        // they only ask the view, which comes back once the menu is done.
        KathosSuiteView* view = _view;
        SuitePlugin* plugin = &_plugin;

        NSMenu* panels = [[NSMenu alloc] initWithTitle:@"Panels"];
        panels.autoenablesItems = NO;
        for (const PanelInfo& p : kPanelInfos) {
            const int id = p.id;
            const bool shown = layout.contains(id);
            KathosMenuItem* item = [KathosMenuItem itemWithTitle:@(p.name) handler:^{
                Layout next = layout;
                if (shown ? next.remove(id) : next.show(id, size.width, size.height)) [view requestLayout:next];
            }];
            item.state = shown ? NSControlStateValueOn : NSControlStateValueOff;
            // The last panel stays.
            item.enabled = !shown || layout.count() > 1;
            [panels addItem:item];
        }
        [panels addItem:[NSMenuItem separatorItem]];
        [panels addItem:[KathosMenuItem itemWithTitle:@"Reset Layout" handler:^{
            [view requestLayout:plugin->defaultLayout()];
        }]];

        [menu addItem:[NSMenuItem separatorItem]];
        NSMenuItem* item = [[NSMenuItem alloc] initWithTitle:@"Panels" action:nil keyEquivalent:@""];
        item.submenu = panels;
        [menu addItem:item];
    }

    // Suite Presets and Theme. Both can replace every panel's editor, the
    // one whose menu is open too, so they wait until the menu is done.
    void addSuiteMenus(NSMenu* menu, NSView* anchor) {
        kathos::ui::PresetSource source{SuitePlugin::factoryPresets(), _plugin.presets(), {}, {}};
        SuitePlugin* plugin = &_plugin;
        source.currentText = [plugin] { return plugin->setup(); };
        std::weak_ptr<SuiteEditor*> weak = _self;
        source.apply = [weak](const std::string& text) {
            later(weak, [text](SuiteEditor& editor) {
                const NSSize max = editor.screenRoom();
                editor._plugin.applySetup(text, points(max.width), points(max.height));
                editor.settingsChanged();
            });
        };
        NSMenuItem* presets = [[NSMenuItem alloc] initWithTitle:@"Suite Presets" action:nil keyEquivalent:@""];
        presets.submenu = kathos::ui::makePresetMenu(source, anchor);
        [menu addItem:presets];

        NSMenu* themes = [[NSMenu alloc] initWithTitle:@"Suite Theme"];
        themes.autoenablesItems = NO;
        const int current = _plugin.theme();
        for (int index : kathos::suite::kThemeMenuOrder) {
            if (index == 0) continue;   // Custom: each panel's own colours
            KathosMenuItem* item = [KathosMenuItem itemWithTitle:@(kathos::suite::themeName(index)) handler:^{
                later(weak, [index](SuiteEditor& editor) {
                    editor._plugin.applyTheme(index);
                    editor.settingsChanged();
                });
            }];
            item.state = index == current ? NSControlStateValueOn : NSControlStateValueOff;
            [themes addItem:item];
            // The phosphors first, then the rest.
            if (index == kathos::suite::kThemeMenuOrder[4]) [themes addItem:[NSMenuItem separatorItem]];
        }
        NSMenuItem* theme = [[NSMenuItem alloc] initWithTitle:@"Suite Theme" action:nil keyEquivalent:@""];
        theme.submenu = themes;
        [menu addItem:theme];
    }

    // The largest editor that fits the screen the window is on, leaving room
    // for a title bar; zero when unknown.
    NSSize screenRoom() const {
        NSScreen* screen = _view.window.screen ?: NSScreen.mainScreen;
        if (screen == nil) return NSZeroSize;
        const NSRect visible = screen.visibleFrame;
        return NSMakeSize(visible.size.width, std::max<CGFloat>(0.0, visible.size.height - kTitleBarRoom));
    }
    static constexpr CGFloat kTitleBarRoom = 40.0;

    // Run `work` on the main queue after the current event, if the editor
    // is still there.
    static void later(std::weak_ptr<SuiteEditor*> weak, std::function<void(SuiteEditor&)> work) {
        dispatch_async(dispatch_get_main_queue(), ^{
            if (const auto editor = weak.lock()) work(**editor);
        });
    }

    SuitePlugin& _plugin;
    KathosSuiteView* _view = nil;
    KathosSettingsWindow* _settings = nil;
    std::array<std::unique_ptr<kathos::Editor>, kPanelCount> _panels;
    // What deferred menu actions hold on to; gone with the editor.
    std::shared_ptr<SuiteEditor*> _self = std::make_shared<SuiteEditor*>(this);
};

} // namespace

std::unique_ptr<kathos::Editor> makeSuiteEditor(SuitePlugin& plugin, uint32_t width, uint32_t height) {
    return std::make_unique<SuiteEditor>(plugin, width, height);
}
