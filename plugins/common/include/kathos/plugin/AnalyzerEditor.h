//
//  AnalyzerEditor.h
//  kathos-plugin-common
//
//  What the analyzers' editors have in common: the analyzer view inside an
//  EditorShell, the settings page and the presets on the module's settings,
//  and the display frames. An editor derives from StreamEditor when it
//  analyses the audio as it comes, else from AnalyzerEditor, and adds its
//  engine, its form and its presets. Plain C++, the same on every system.
//

#pragma once

#include "kathos/plugin/Editor.h"
#include "kathos/plugin/EditorSupport.h"
#include "kathos/plugin/Module.h"

#include <kathos/core/AudioRing.h>
#include <kathos/render/EditorShell.h>

#include <algorithm>
#include <cassert>
#include <cmath>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace kathos::editor {

// `S` is the module's settings, `View` the analyzer's view: made with its size,
// with native() as EditorShell takes it. A derived class calls apply() at the
// end of its constructor and close() in its destructor: the calls below reach
// its own members, which exist only between the two.
template <class S, class View>
class AnalyzerEditor : public Editor, private ui::EditorClient {
public:
    using Presets = std::vector<std::pair<std::string, S>>;

    bool attach(void* parent) override {
        if (!_shell->attach(parent)) return false;
        resume();
        return true;
    }

    void setSize(double width, double height) override { _shell->setSize({width, height}); }
    void setScale(double scale) override { _shell->setScale(scale); }

    void setVisible(bool visible) override {
        _shell->setVisible(visible);
        if (visible) resume();
    }

    void* view() const override { return _shell->view(); }
    void* settingsWindow() override { return _shell->settingsWindow(); }
    ui::EditorShell* shell() override { return _shell.get(); }
    void showAbout() override { _shell->showAbout(); }

    void settingsChanged() override {
        _settings = _module.settings();
        _loads = _module.loads();
        apply();
        _shell->reloadSettings();
    }

protected:
    // `title` and `description` as ui::EditorInfo has them.
    AnalyzerEditor(Module<S>& module, uint32_t width, uint32_t height, const char* title, const char* description)
        : _module(module), _plugin(module.plugin()), _settings(module.settings()), _view(sizeOf(width, height)),
          _loads(module.loads()),
          _shell(std::make_unique<ui::EditorShell>(
              static_cast<ui::EditorClient&>(*this), _view.native(), sizeOf(width, height),
              ui::EditorInfo{title, KATHOS_VERSION, description, KATHOS_PROJECT_URL})) {
        _params.changed(_plugin);
    }

    ~AnalyzerEditor() override { assert(!_shell && "the derived destructor calls close()"); }

    // The editor leaves the host's window; nothing calls back into it after
    // this.
    void close() { _shell.reset(); }

    // --- What an editor adds. All on the main thread. ---

    // The settings page; its rows edit _settings.
    ui::Form buildForm() override = 0;
    virtual Presets factoryPresets() const = 0;
    // Push _settings to the view and the engine.
    virtual void apply() = 0;
    // The editor is shown (again): continue at "now" rather than with what
    // played while it was not.
    virtual void resume() = 0;
    // Every display frame, also while frozen.
    virtual void tick(double now) = 0;
    // Its own items at the end of the right-click menu.
    ui::Menu menuItems() override { return {}; }
    // Every display frame: keepToolbarLeftOf(), where labels are drawn there.
    virtual void placeToolbar() {}

    // --- What it can use. ---

    // The editor changed _settings: to the module, and back as it keeps them.
    void edited() {
        _module.setSettings(_settings);
        _settings = _module.settings();
        apply();
    }
    // The same from outside the settings page, which then shows it.
    void editedInView() {
        edited();
        _shell->reloadSettings();
    }

    // The theme's main color, which the brand takes, as the logo README asks,
    // and light, dark or the system's.
    void applyLook(uint32_t light, uint32_t dark) {
        _shell->setBrand(light, dark);
        _shell->setAppearance(_settings.appearance);
    }

    // A menu item that sets one of the settings, ticked while it has the value.
    ui::MenuItem choice(std::string title, int S::* setting, int value) {
        return {std::move(title),
                [this, setting, value] {
                    _settings.*setting = value;
                    editedInView();
                },
                _settings.*setting == value};
    }

    // The toolbar stays over the plot, left of the labels in its last `width`
    // points.
    void keepToolbarLeftOf(double width) {
        constexpr double kGap = 8.0;
        if (std::fabs(_shell->toolbarInsetRight() - (width + kGap)) > 0.5) _shell->setToolbarInsetRight(width + kGap);
    }

    Module<S>& _module;
    PluginBase& _plugin;   // parameters and source
    S _settings;           // what the settings page edits
    View _view;

private:
    static ui::Size sizeOf(uint32_t width, uint32_t height) {
        return {static_cast<double>(width), static_cast<double>(height)};
    }

    void formEdited() final {
        // A text field in the settings can still be edited when the editor
        // closes: it hands over its value while the shell goes. Not when a load
        // closes it (Kathos Suite, a preset without this panel): what was
        // loaded stays.
        if (_shell) edited();
        else if (_loads == _module.loads()) _module.setSettings(_settings);
    }
    bool isFrozen() const final { return _plugin.frozen(); }
    void toggleFreeze() final { editor::toggleFreeze(_plugin); }
    bool requestResize(ui::Size size) final {
        return _plugin.requestEditorResize(static_cast<uint32_t>(std::max(0.0, size.w)),
                                           static_cast<uint32_t>(std::max(0.0, size.h)));
    }
    ui::PresetSource presetSource() final {
        return editor::presetSource<S>(_module, factoryPresets(), [this](const S& s) { applyPreset(s); });
    }

    void frame(double now) final {
        placeToolbar();
        if (_params.changed(_plugin)) {
            _shell->reloadSettings();
            _plugin.reloadAppSettings();
        }
        _shell->refresh();
        tick(now);
    }

    void applyPreset(const S& preset) {
        S s = preset;
        s.appearance = _settings.appearance;
        _module.setSettings(s);
        settingsChanged();
    }

    unsigned _loads;                           // the module's, when _settings was read
    std::unique_ptr<ui::EditorShell> _shell;   // until close()
    ParamWatch _params;
};

// An editor that analyses the audio as it comes: every frame takes what was
// received since the one before. Frozen, the picture holds, and continues from
// "now" on release.
template <class S, class View>
class StreamEditor : public AnalyzerEditor<S, View> {
protected:
    // `maxFrames`: the most audio frames taken in one display frame.
    StreamEditor(Module<S>& module, uint32_t width, uint32_t height, const char* title,
                 const char* description, size_t maxFrames)
        : AnalyzerEditor<S, View>(module, width, height, title, description), _reader(module.ring()),
          _lr(maxFrames * 2) {}

    // A display frame while not frozen, `elapsed` seconds after the last one.
    virtual void advance(double elapsed) = 0;

    void resume() override { _reader.skipToNow(); }

    // The audio since the last call, at most `maxFrames`, with the input gain:
    // interleaved L/R in _lr. Returns the frames read.
    size_t readAudio(size_t maxFrames) {
        const size_t frames = _reader.readNew(_lr.data(), std::min(maxFrames, _lr.size() / 2)).frames;
        const float gain = this->_plugin.analysisGain();
        if (gain != 1.0f) {
            for (size_t i = 0; i < frames * 2; ++i) _lr[i] *= gain;
        }
        return frames;
    }
    size_t readAudio() { return readAudio(_lr.size() / 2); }

    AudioRingReader _reader;
    std::vector<float> _lr;

private:
    void tick(double now) final {
        if (this->_plugin.frozen()) {
            _wasFrozen = true;
            return;
        }
        if (_wasFrozen) {
            _wasFrozen = false;
            _reader.skipToNow();
            _lastTick = now;
        }
        const double elapsed = _lastTick > 0 ? now - _lastTick : 1.0 / 60.0;
        _lastTick = now;
        advance(elapsed);
    }

    double _lastTick = 0.0;
    bool _wasFrozen = false;
};

} // namespace kathos::editor
