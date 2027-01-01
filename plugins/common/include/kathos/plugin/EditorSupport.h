//
//  EditorSupport.h
//  kathos-plugin-common
//
//  Pieces every editor shares: settings rows for the parameters and the
//  appearance, the freeze toggle, and the Presets menu's source. Header-only
//  plain C++, the same on every system.
//

#pragma once

#include "kathos/plugin/Editor.h"
#include "kathos/plugin/Module.h"
#include "kathos/plugin/Platform.h"
#include "kathos/plugin/PluginBase.h"

#include <kathos/core/Appearance.h>
#include <kathos/core/PresetStore.h>
#include <kathos/core/StateCodec.h>
#include <kathos/render/Form.h>
#include <kathos/render/PresetSource.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <iterator>
#include <string>
#include <utility>
#include <vector>

namespace kathos::editor {

// A value for a settings row, by a printf format with one %f.
inline std::string fmt(const char* format, double v) {
    char s[48];
    std::snprintf(s, sizeof(s), format, v);
    return s;
}

inline void toggleFreeze(PluginBase& plugin) {
    plugin.beginParamEdit(PluginBase::kParamFreeze);
    plugin.setParamFromEditor(PluginBase::kParamFreeze, plugin.frozen() ? 0.0 : 1.0);
    plugin.endParamEdit(PluginBase::kParamFreeze);
}

// In Kathos Suite one parameter serves every panel: said in its help.
inline std::string sharedNote(const PluginBase& plugin, const char* what) {
    return plugin.hasPanels() ? std::string(" In Kathos Suite ") + what + " applies to every panel at once." : "";
}

inline ui::Row inputGainRow(PluginBase& plugin) {
    PluginBase* p = &plugin;
    ui::Row r = ui::slider(
        "Input gain", PluginBase::kGainMinDb, PluginBase::kGainMaxDb,
        [p] { return p->paramValue(PluginBase::kParamGain); },
        [p](double v) { p->setParamFromEditor(PluginBase::kParamGain, v); },
        [](double v) { return fmt("%+.1f dB", v); },
        "Boosts or cuts the signal before it is analysed. The audio passing through is never changed." +
            sharedNote(plugin, "the input gain"));
    r.step = 0.5;
    r.begin = [p] { p->beginParamEdit(PluginBase::kParamGain); };
    r.end = [p] { p->endParamEdit(PluginBase::kParamGain); };
    return r;
}

inline ui::Row freezeRow(PluginBase& plugin) {
    PluginBase* p = &plugin;
    ui::Row r = ui::checkbox(
        "Freeze display", [p] { return p->frozen(); },
        [p](bool v) { p->setParamFromEditor(PluginBase::kParamFreeze, v ? 1.0 : 0.0); },
        "Hold the picture still. Also available as an automatable parameter." + sharedNote(plugin, "freezing"));
    r.begin = [p] { p->beginParamEdit(PluginBase::kParamFreeze); };
    r.end = [p] { p->endParamEdit(PluginBase::kParamFreeze); };
    return r;
}

// When the displays show the audio, under a "Sync" heading.
inline void addSyncSection(ui::Form& f, PluginBase& plugin) {
    PluginBase* p = &plugin;
    f.push_back(ui::section("Sync"));
    if (p->outputLatencyAvailable()) {
        ui::Row follow = ui::checkbox(
            "Follow the output device", [p] { return p->followsOutputLatency(); },
            [p](bool v) { p->setFollowsOutputLatency(v); },
            "The picture waits as long as the output device takes to play the audio, so that you see it when "
            "you hear it: hardly at all on an audio interface, up to a third of a second on Bluetooth "
            "headphones. The audio is never delayed.");
        follow.enabled = [p] { return p->analysesOutput(); };
        f.push_back(std::move(follow));
    }
    // Without a figure from the system there is nothing to take away from.
    const double least = p->outputLatencyAvailable() ? -PluginBase::kDelayOffsetMaxMs : 0;
    ui::Row r = ui::slider(
        p->outputLatencyAvailable() ? "Adjust" : "Display delay", least, PluginBase::kDelayOffsetMaxMs,
        [p] { return p->delayOffsetMs(); }, [p](double v) { p->setDelayOffsetMs(static_cast<int>(std::lround(v))); },
        [p](double v) {
            if (!p->outputLatencyAvailable()) return fmt("%.0f ms", v);
            return fmt("%+.0f", v) + fmt(" (now %.0f ms)", p->displayDelay() * 1000.0);
        },
        p->outputLatencyAvailable()
            ? "Milliseconds on top of that, when the picture is still early (to the right) or late (to the left). "
              "Judge it by single hits: with a steady beat, a whole beat off looks right too. "
              "Remembered for each output device, in all Kathos plugins and apps."
            : "Raise it until the picture and the sound agree: Bluetooth headphones play 150 to 300 ms late.");
    r.step = 5.0;
    f.push_back(std::move(r));
}

// Input gain and Freeze display under an "Input" heading, and the sync
// with the output. A single plugin shows them on its own tab; Kathos Suite,
// where one value serves every panel, shows them once on the General tab
// instead.
inline void addInputSection(ui::Form& f, PluginBase& plugin) {
    f.push_back(ui::section("Input"));
    f.push_back(inputGainRow(plugin));
    f.push_back(freezeRow(plugin));
    addSyncSection(f, plugin);
}

// A checkbox per panel of an editor that has several, hidden ones too: a
// panel's own tab is only there while it is shown.
inline void addPanelsSection(ui::Form& f, Editor& editor) {
    const auto panels = editor.panels();
    if (panels.empty()) return;
    f.push_back(ui::section("Panels"));
    Editor* e = &editor;
    for (size_t i = 0; i < panels.size(); ++i) {
        ui::Row r = ui::checkbox(panels[i].name, [e, i] { return e->panels()[i].shown; },
                                 [e, i](bool v) { e->showPanel(i, v); }, panels[i].about);
        r.enabled = [e, i] {
            const auto now = e->panels();
            return !now[i].shown || std::count_if(now.begin(), now.end(), [](const auto& p) { return p.shown; }) > 1;
        };
        f.push_back(std::move(r));
    }
}

// The host's bars and beats in a picture that scrolls.
inline ui::Row beatLinesRow(bool& shown) {
    bool* b = &shown;
    return ui::checkbox("Show bars and beats", [b] { return *b; }, [b](bool v) { *b = v; },
                        "Lines at the bars and beats of the song while the host plays, each bar with its number");
}

// Standalone apps only: where the audio comes from.
inline ui::Row inputSourceRow(PluginBase& plugin) {
    PluginBase* p = &plugin;
    ui::Row r = ui::popup(
        "Source", {{"System audio", PluginBase::SourceSystemAudio}, {"Input device", PluginBase::SourceInput}},
        [p] { return p->inputSource(); }, [p](int v) { p->setInputSource(v); },
        std::string("System audio: everything ") + platform::thisComputer() +
            " plays. Input device: the device chosen under Input device.");
    r.visible = [p] { return p->systemAudioAvailable(); };
    return r;
}

inline ui::Row appearanceRow(int& appearance) {
    int* a = &appearance;
    return ui::popup(
        "Appearance", {{"Follow system", AppearanceAuto}, {"Light", AppearanceLight}, {"Dark", AppearanceDark}},
        [a] { return *a; }, [a](int v) { *a = v; }, "Light or dark colors for this instance");
}

// Theme popup items from a theme table with a `name` per entry.
template <class Themes>
std::vector<std::pair<std::string, int>> themeChoices(const Themes& themes) {
    std::vector<std::pair<std::string, int>> out;
    int i = 0;
    for (const auto& t : themes) out.emplace_back(t.name, i++);
    return out;
}

// The same, listed in `order` (theme indices).
template <class Themes, class Order>
std::vector<std::pair<std::string, int>> themeChoices(const Themes& themes, const Order& order) {
    std::vector<std::pair<std::string, int>> out;
    for (int i : order) out.emplace_back(themes[i].name, i);
    return out;
}

// The theme popup of settings with a `theme`, 0 for custom colors, and an
// applyTheme().
template <class S>
ui::Row themeRow(S& settings, std::vector<std::pair<std::string, int>> choices, std::string help) {
    S* s = &settings;
    return ui::popup(
        "Theme", std::move(choices), [s] { return s->theme; },
        [s](int v) {
            if (v == 0) s->theme = 0;
            else applyTheme(*s, v);
        },
        std::move(help));
}

// The text size popup: the analyzer's four sizes in points.
inline ui::Row textSizeRow(int& textSize, const int (&sizes)[4], std::string help) {
    static constexpr const char* kNames[] = {"Small", "Medium", "Large", "Extra large"};
    std::vector<std::pair<std::string, int>> choices;
    for (size_t i = 0; i < std::size(sizes); ++i) {
        choices.emplace_back(std::string(kNames[i]) + " (" + std::to_string(sizes[i]) + " pt)", sizes[i]);
    }
    int* size = &textSize;
    return ui::popup("Text size", std::move(choices), [size] { return *size; }, [size](int v) { *size = v; },
                     std::move(help));
}

// Gain and freeze as last seen, to notice host automation once per frame, and
// the display delay, which the settings page shows.
struct ParamWatch {
    double gain = 0.0;
    bool frozen = false;
    long delayMs = 0;

    // True when any of them changed since the last call.
    bool changed(const PluginBase& plugin) {
        const double g = plugin.paramValue(PluginBase::kParamGain);
        const bool f = plugin.frozen();
        const long d = std::lround(plugin.displayDelay() * 1000.0);
        const bool c = g != gain || f != frozen || d != delayMs;
        delayMs = d;
        gain = g;
        frozen = f;
        return c;
    }
};

// Presets for a module whose settings type `S` has visitFields. Applying a
// preset keeps the instance's appearance: that is a viewing preference, not
// part of a sound or look someone shares.
template <class S, class Apply>
ui::PresetSource presetSource(Module<S>& module, std::vector<std::pair<std::string, S>> factory, Apply apply) {
    ui::PresetSource src{{}, module.presets(), {}, {}};
    for (const auto& [name, settings] : factory) src.factory.emplace_back(name, encodeSettings(settings));
    Module<S>* m = &module;
    src.currentText = [m] { return m->encode(); };
    src.apply = [apply](const std::string& text) {
        S s;
        decodeSettings(text, s);
        apply(s);
    };
    return src;
}

} // namespace kathos::editor
