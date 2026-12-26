//
//  AnalyzerEditor.h
//  kathos-plugin-common
//
//  What the analyzers' editors have in common: the analyzer view inside a
//  KathosEditorRootView, the settings page and the presets on the module's
//  settings, and the display frames. An editor derives from StreamEditor when
//  it analyses the audio as it comes, else from AnalyzerEditor, and adds its
//  engine, its form and its presets. Header-only Objective-C++, as
//  EditorSupport.h.
//

#pragma once

#include "kathos/plugin/Editor.h"
#include "kathos/plugin/EditorSupport.h"
#include "kathos/plugin/Module.h"

#include <kathos/core/AudioRing.h>
#import <kathos/render/AnimatedView.h>
#import <kathos/render/EditorRootView.h>
#import <kathos/render/Menus.h>

#include <algorithm>
#include <cassert>
#include <cmath>
#include <string>
#include <utility>
#include <vector>

namespace kathos::editor {

// `S` is the module's settings, `View` the analyzer's KathosAnimatedView. A
// derived class calls apply() at the end of its constructor and close() in its
// destructor: the calls below reach its own members, which exist only between
// the two.
template <class S, class View>
class AnalyzerEditor : public Editor {
public:
    using Presets = std::vector<std::pair<std::string, S>>;

    bool attach(void* parent) override {
        NSView* parentView = (__bridge NSView*)parent;
        if (parentView == nil) return false;
        [parentView addSubview:_root];
        resume();
        return true;
    }

    void setSize(uint32_t width, uint32_t height) override { [_root setFrameSize:NSMakeSize(width, height)]; }

    void setVisible(bool visible) override {
        _root.hidden = !visible;
        if (visible) resume();
    }

    void* view() const override { return (__bridge void*)_root; }
    void* settingsWindow() override { return (__bridge void*)_root.settingsWindow; }
    void showAbout() override { [_root showAbout]; }

    void settingsChanged() override {
        _settings = _module.settings();
        apply();
        [_root reloadSettings];
    }

protected:
    // `title` and `description` as KathosEditorRootView takes them.
    AnalyzerEditor(Module<S>& module, uint32_t width, uint32_t height, NSString* title, NSString* description)
        : _module(module), _plugin(module.plugin()), _settings(module.settings()) {
        _params.changed(_plugin);

        const NSRect frame = NSMakeRect(0, 0, width, height);
        _view = [[View alloc] initWithFrame:frame];
        _root = [[KathosEditorRootView alloc] initWithFrame:frame content:_view title:title];
        [_root setVersion:@KATHOS_VERSION description:description url:@KATHOS_PROJECT_URL];

        AnalyzerEditor* editor = this;
        _root.makeForm = ^ui::Form { return editor->buildForm(); };
        _root.settingsPanel.onChange = ^{ editor->edited(); };
        _root.presetMenu = ^NSMenu* { return editor->presetMenu(); };
        _root.isFrozen = ^BOOL { return editor->_plugin.frozen(); };
        _root.toggleFreeze = ^{ kathos::editor::toggleFreeze(editor->_plugin); };
        _root.requestResize = ^BOOL(NSSize size) {
            return editor->_plugin.requestEditorResize(static_cast<uint32_t>(std::max(0.0, size.width)),
                                                       static_cast<uint32_t>(std::max(0.0, size.height)));
        };
        _root.extendMenu = ^(NSMenu* menu) { editor->addMenuItems(menu); };
        _view.onFrame = ^(double timestamp) { editor->frame(timestamp); };
    }

    ~AnalyzerEditor() override {
        assert(_root == nil && "the derived destructor calls close()");
        close();
    }

    // The views go; nothing calls back into the editor after this.
    void close() {
        [_view stopAnimating];
        [_root detach];
        _root = nil;
        _view = nil;
    }

    // --- What an editor adds. All on the main thread. ---

    // The settings page; its rows edit _settings.
    virtual ui::Form buildForm() = 0;
    virtual Presets factoryPresets() const = 0;
    // Push _settings to the view and the engine.
    virtual void apply() = 0;
    // The editor is shown (again): continue at "now" rather than with what
    // played while it was not.
    virtual void resume() = 0;
    // Every display frame, also while frozen.
    virtual void tick(double now) = 0;
    // Its own items at the end of the right-click menu.
    virtual void addMenuItems(NSMenu* menu) { (void)menu; }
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
        [_root reloadSettings];
    }

    // The theme's main color, which the brand takes, as the logo README asks,
    // and light, dark or the system's.
    void applyLook(uint32_t light, uint32_t dark) {
        [_root setBrandLightColor:light darkColor:dark];
        [_root setAppearanceMode:_settings.appearance];
    }

    // A menu item that sets one of the settings, ticked while it has the value.
    void addChoice(NSMenu* menu, NSString* title, int S::* setting, int value) {
        AnalyzerEditor* editor = this;
        KathosMenuItem* item = [KathosMenuItem itemWithTitle:title handler:^{
            editor->_settings.*setting = value;
            editor->editedInView();
        }];
        item.state = _settings.*setting == value ? NSControlStateValueOn : NSControlStateValueOff;
        [menu addItem:item];
    }

    // The toolbar stays over the plot, left of the labels in its last `width`
    // points.
    void keepToolbarLeftOf(CGFloat width) {
        constexpr CGFloat kGap = 8.0;
        if (std::fabs(_root.toolbarInsetRight - (width + kGap)) > 0.5) _root.toolbarInsetRight = width + kGap;
    }

    Module<S>& _module;
    PluginBase& _plugin;   // parameters and source
    S _settings;           // what the settings page edits
    View* _view = nil;
    KathosEditorRootView* _root = nil;

private:
    void frame(double now) {
        placeToolbar();
        if (_params.changed(_plugin)) {
            [_root reloadSettings];
            _plugin.reloadAppSettings();
        }
        [_root refreshFreeze];
        [_root snapContentToPixels];
        tick(now);
    }

    NSMenu* presetMenu() {
        AnalyzerEditor* editor = this;
        return ui::makePresetMenu(
            presetSource<S>(_module, factoryPresets(), [editor](const S& s) { editor->applyPreset(s); }),
            _root.dialogAnchor);
    }

    void applyPreset(const S& preset) {
        S s = preset;
        s.appearance = _settings.appearance;
        _module.setSettings(s);
        settingsChanged();
    }

    ParamWatch _params;
};

// An editor that analyses the audio as it comes: every frame takes what was
// received since the one before. Frozen, the picture holds, and continues from
// "now" on release.
template <class S, class View>
class StreamEditor : public AnalyzerEditor<S, View> {
protected:
    // `maxFrames`: the most audio frames taken in one display frame.
    StreamEditor(Module<S>& module, uint32_t width, uint32_t height, NSString* title, NSString* description,
                 size_t maxFrames)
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
