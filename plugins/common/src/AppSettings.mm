//
//  AppSettings.mm
//  kathos-plugin-common
//
//  Compiled into each plugin, beside its editor: it uses the render
//  library's Objective-C classes, whose names differ per plugin.
//

#include "kathos/plugin/AppSettings.h"

#include "kathos/plugin/Editor.h"
#include "kathos/plugin/EditorSupport.h"
#include "kathos/plugin/PluginBase.h"

#import <kathos/render/Menus.h>
#import <kathos/render/SettingsPanel.h>
#import <kathos/render/SettingsWindow.h>

#include <algorithm>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace kathos {

namespace {

using namespace kathos::ui;

constexpr int kNoInput = -1;
// Tried in this order when the devices chosen do not offer the current rate.
constexpr uint32_t kPreferredRates[] = {48000, 44100};

class AppSettingsPage final : public AppSettings {
public:
    AppSettingsPage(PluginBase& plugin, Editor& editor) : _plugin(plugin) {
        _window = (__bridge KathosSettingsWindow*)editor.settingsWindow();
        _editorView = (__bridge NSView*)editor.view();
        _panel = [[KathosSettingsPanel alloc] initWithFrame:NSMakeRect(0, 0, 540, 600) title:@"General"];
        _panel.version = @"v" KATHOS_VERSION;

        AppSettingsPage* page = this;
        KathosSettingsWindow* window = _window;
        _panel.onDone = ^{ [window close]; };
        [_window addPage:_panel tabTitle:@"General" order:-1 prepare:^{ page->prepare(); }];
        // In a host (Kathos Suite) the page holds only the shared input values:
        // the window and the menus are the host's.
        if (!plugin.hasAppSettings()) return;
        // The editor is in its window once the app has attached it.
        std::weak_ptr<int> alive = _alive;
        dispatch_async(dispatch_get_main_queue(), ^{
            if (!alive.expired()) page->applyWindow();
        });

        // The app menu's About item shows the plugin's own dialog (version,
        // description, link, third-party notices) instead of the standard
        // panel. Only the app's own menu.
        _aboutItem = findAboutItem();
        if (_aboutItem) {
            Editor* target = &editor;
            _aboutHandler = [KathosMenuItem itemWithTitle:@"" handler:^{ target->showAbout(); }];
            _aboutItem.target = _aboutHandler;
            _aboutItem.action = _aboutHandler.action;
        }
    }

    ~AppSettingsPage() override {
        if (_aboutItem) {
            _aboutItem.target = nil;
            _aboutItem.action = @selector(orderFrontStandardAboutPanel:);
        }
        [_window removePage:_panel];
        _panel = nil;
    }

    void show() override {
        if (_window == nil) return;
        [_window showPage:_panel besideWindow:_editorView.window];
    }

    void reload() override {
        applyWindow();
        if (!_panel.hidden) [_panel reload];
    }

    // The settings window goes with it, so it is not left behind.
    void applyWindow() override {
        if (!_plugin.hasAppSettings()) return;
        const NSWindowLevel level = _plugin.keepOnTop() ? NSFloatingWindowLevel : NSNormalWindowLevel;
        _editorView.window.level = level;
        _window.level = level;
    }

private:
    // Each time the tab comes up: the devices may have changed meanwhile.
    void prepare() {
        [_panel setForm:buildForm()];
        _panel.appearance = _editorView.appearance;
    }

    Form buildForm() {
        PluginBase* p = &_plugin;
        _inputs = p->audioDevices(true);
        const auto devicesUsed = [p] { return p->inputSource() == PluginBase::SourceInput; };
        const auto appOnly = [p] { return p->hasAppSettings(); };

        Form f;
        f.push_back(section("Audio"));
        f.back().visible = appOnly;
        f.push_back(kathos::editor::inputSourceRow(_plugin));

        f.push_back(section("Input device"));
        f.back().visible = appOnly;

        std::vector<std::pair<std::string, int>> inputs{{"None", kNoInput}};
        for (const auto& d : _inputs) inputs.emplace_back(d.name, static_cast<int>(d.id));
        Row in = popup(
            "Input device", std::move(inputs),
            [p] {
                const auto s = p->audioSetup();
                return s.useInput ? static_cast<int>(s.inputId) : kNoInput;
            },
            [this](int v) {
                auto s = _plugin.audioSetup();
                s.useInput = v != kNoInput;
                if (s.useInput) s.inputId = static_cast<uint32_t>(v);
                apply(s);
            },
            "What the analyzers listen to while Source is Input device.");
        in.enabled = devicesUsed;
        in.visible = appOnly;
        f.push_back(std::move(in));

        // Pairs: 1/2, 3/4, ... and a last odd channel alone.
        std::vector<std::pair<std::string, int>> channels;
        const PluginBase::AudioDevice* input = chosenInput(_plugin.audioSetup());
        const uint32_t channelCount = input != nullptr ? input->channels : 0;
        for (uint32_t c = 0; c < channelCount; c += 2) {
            channels.emplace_back(c + 1 < channelCount ? std::to_string(c + 1) + "/" + std::to_string(c + 2)
                                                       : std::to_string(c + 1),
                                  static_cast<int>(c));
        }
        Row ch = popup(
            "Input channels", std::move(channels), [p] { return static_cast<int>(p->audioSetup().inputFirstChannel); },
            [this](int v) {
                auto s = _plugin.audioSetup();
                s.inputFirstChannel = static_cast<uint32_t>(v);
                apply(s);
            },
            "The two channels read, as left and right. To analyse what an audio interface plays, send its "
            "output back to one of its inputs (on RME interfaces: Loopback in TotalMix FX) and pick that "
            "input's channels.");
        ch.enabled = [p, channelCount] { return p->inputSource() == PluginBase::SourceInput && channelCount > 2; };
        ch.visible = appOnly;
        f.push_back(std::move(ch));

        std::vector<std::pair<std::string, int>> rates;
        for (uint32_t r : inputRates(_plugin.audioSetup())) rates.emplace_back(std::to_string(r) + " Hz", static_cast<int>(r));
        Row rate = popup(
            "Sample rate", std::move(rates), [p] { return p->audioSetup().sampleRate; },
            [this](int v) {
                auto s = _plugin.audioSetup();
                s.sampleRate = v;
                apply(s);
            },
            "Rates the input device offers.");
        rate.enabled = devicesUsed;
        rate.visible = appOnly;
        f.push_back(std::move(rate));

        Row reset = button("Reset to System Default", [this] { apply(_plugin.defaultAudioSetup()); },
                           "The input device chosen in System Settings > Sound, channels 1/2.");
        reset.enabled = devicesUsed;
        reset.visible = appOnly;
        f.push_back(std::move(reset));

        // Kathos Suite's panels share these, so they are here instead of on
        // each panel's tab.
        if (_plugin.hasPanels()) kathos::editor::addInputSection(f, _plugin);

        f.push_back(section("Window"));
        f.back().visible = appOnly;
        Row titleBar = checkbox(
            "Show title bar", [p] { return p->titleBarVisible(); }, [p](bool v) { p->setTitleBarVisible(v); },
            "Hidden, the analyzers fill the window. Drag the window's top edge to move it, or hold \u2318 and "
            "drag anywhere in it. The close, minimize and zoom buttons appear while the pointer is over the "
            "top edge.");
        titleBar.visible = appOnly;
        f.push_back(std::move(titleBar));
        Row onTop = checkbox(
            "Keep on top", [p] { return p->keepOnTop(); }, [p](bool v) { p->setKeepOnTop(v); },
            "The window stays above other apps' windows, so the analyzers stay in view while you work "
            "in another app.");
        onTop.visible = appOnly;
        f.push_back(std::move(onTop));
        return f;
    }

    // The input device `s` chooses, as the form lists it; null for none.
    const PluginBase::AudioDevice* chosenInput(const PluginBase::AudioSetup& s) const {
        if (!s.useInput) return nullptr;
        const auto it = std::find_if(_inputs.begin(), _inputs.end(), [&s](const auto& d) { return d.id == s.inputId; });
        return it == _inputs.end() ? nullptr : &*it;
    }

    // Sample rates the input device of `s` offers. The app opens no output
    // device for the analyzers, so the input alone sets the rate.
    std::vector<uint32_t> inputRates(const PluginBase::AudioSetup& s) const {
        const PluginBase::AudioDevice* in = chosenInput(s);
        if (in == nullptr) return {};
        std::vector<uint32_t> rates = in->sampleRates;
        std::sort(rates.begin(), rates.end());
        return rates;
    }

    // Reopen the audio with `s`, at a rate the input offers and channels it
    // has, then show the rates and channels of the device now chosen.
    void apply(PluginBase::AudioSetup s) {
        if (const PluginBase::AudioDevice* in = chosenInput(s); in != nullptr && s.inputFirstChannel >= in->channels) {
            s.inputFirstChannel = 0;
        }
        const std::vector<uint32_t> rates = inputRates(s);
        const auto offered = [&rates](uint32_t r) { return std::find(rates.begin(), rates.end(), r) != rates.end(); };
        if (!rates.empty() && (s.sampleRate <= 0 || !offered(static_cast<uint32_t>(s.sampleRate)))) {
            s.sampleRate = static_cast<int32_t>(rates.front());
            for (uint32_t r : kPreferredRates) {
                if (offered(r)) {
                    s.sampleRate = static_cast<int32_t>(r);
                    break;
                }
            }
        }
        _plugin.setAudioSetup(s);
        // After the control that called this has finished with its row.
        __weak KathosSettingsPanel* panel = _panel;
        std::weak_ptr<int> alive = _alive;
        AppSettingsPage* page = this;
        dispatch_async(dispatch_get_main_queue(), ^{
            if (alive.expired() || panel == nil || panel.hidden) return;
            page->prepare();
        });
    }

    PluginBase& _plugin;
    // The app menu's "About <app>" item, nil if not found.
    static NSMenuItem* findAboutItem() {
        NSMenu* appMenu = NSApp.mainMenu.itemArray.firstObject.submenu;
        for (NSMenuItem* item in appMenu.itemArray) {
            if (item.action == @selector(orderFrontStandardAboutPanel:)) return item;
        }
        return nil;
    }

    KathosSettingsWindow* _window = nil;
    NSView* _editorView = nil;
    NSMenuItem* _aboutItem = nil;
    KathosMenuItem* _aboutHandler = nil;   // the About item's target, which it does not retain
    KathosSettingsPanel* _panel = nil;
    std::vector<PluginBase::AudioDevice> _inputs;   // as the form lists them
    std::shared_ptr<int> _alive = std::make_shared<int>(0);
};

} // namespace

std::unique_ptr<AppSettings> makeAppSettings(PluginBase& plugin, Editor& editor) {
    if (editor.settingsWindow() == nullptr) return nullptr;
    return std::make_unique<AppSettingsPage>(plugin, editor);
}

} // namespace kathos
