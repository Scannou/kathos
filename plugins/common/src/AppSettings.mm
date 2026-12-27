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

constexpr int kNoInput = -1;   // else the index in _inputs
constexpr int kDeviceRate = 0;

class AppSettingsPage final : public AppSettings {
public:
    AppSettingsPage(PluginBase& plugin, Editor& editor) : _plugin(plugin), _editor(editor) {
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
            if (alive.expired()) return;
            page->applyWindow();
            page->tellMissingInput();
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
    // The app started without the device it is to listen to. It opens no
    // other, so without a word the window would just stay empty.
    void tellMissingInput() {
        const std::string name = _plugin.missingAudioInput();
        if (name.empty() || _editorView.window == nil) return;
        NSAlert* alert = [[NSAlert alloc] init];
        alert.messageText = [NSString stringWithFormat:@"\u201C%@\u201D is not connected", @(name.c_str())];
        alert.informativeText = @"It is the input device chosen for this app, which gets no audio without it. "
                                @"Connect it and choose it in the audio settings, or choose another device or source there.";
        [alert addButtonWithTitle:@"OK"];
        [alert addButtonWithTitle:@"Audio Settings\u2026"];
        // The app can still be quit with the message open.
        alert.window.preventsApplicationTerminationWhenModal = NO;
        dialogOpened(alert.window, _editorView);
        std::weak_ptr<int> alive = _alive;
        AppSettingsPage* page = this;
        [alert beginSheetModalForWindow:_editorView.window completionHandler:^(NSModalResponse r) {
            if (r == NSAlertSecondButtonReturn && !alive.expired()) page->show();
        }];
    }

    // Each time the tab comes up: the devices may have changed meanwhile.
    void prepare() {
        [_panel setForm:buildForm()];
        _panel.appearance = _editorView.appearance;
    }

    Form buildForm() {
        PluginBase* p = &_plugin;
        _inputs = p->audioInputs();
        const auto devicesUsed = [p] { return p->inputSource() == PluginBase::SourceInput; };
        const auto appOnly = [p] { return p->hasAppSettings(); };

        Form f;
        f.push_back(section("Audio"));
        f.back().visible = appOnly;
        // The rows below depend on it: what is open, and why nothing is.
        Row source = kathos::editor::inputSourceRow(_plugin);
        source.set = [this, set = std::move(source.set)](double v) {
            set(v);
            showWhenApplied(20);
        };
        f.push_back(std::move(source));

        f.push_back(section("Input device"));
        f.back().visible = appOnly;

        const std::string notice = p->audioInputNotice();
        std::vector<std::pair<std::string, int>> inputs{{"None", kNoInput}};
        for (size_t i = 0; i < _inputs.size(); ++i) inputs.emplace_back(_inputs[i].name, static_cast<int>(i));
        Row in = popup(
            "Input device", std::move(inputs),
            [this] {
                const auto* d = chosenInput(_plugin.audioSetup());
                return d != nullptr ? static_cast<int>(d - _inputs.data()) : kNoInput;
            },
            [this](int v) {
                PluginBase::AudioSetup s;
                s.useInput = v >= 0 && static_cast<size_t>(v) < _inputs.size();
                if (s.useInput) s = _plugin.audioSetupOn(_inputs[static_cast<size_t>(v)]);
                apply(s);
            },
            notice.empty() ? "What the analyzers listen to while Source is Input device." : notice);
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
                applyToDevice(s);
            },
            "The two channels read, as left and right. To analyse what an audio interface plays, send its "
            "output back to one of its inputs (on RME interfaces: Loopback in TotalMix FX) and pick that "
            "input's channels.");
        ch.enabled = [p, channelCount] { return p->inputSource() == PluginBase::SourceInput && channelCount > 2; };
        ch.visible = appOnly;
        f.push_back(std::move(ch));

        // Known only while the input is open.
        const bool open = channelCount > 0 && devicesUsed() && _plugin.audioSampleRate() > 0;
        std::vector<std::pair<std::string, int>> rates{
            {open ? "Set by the device (" + std::to_string(_plugin.audioSampleRate()) + " Hz)" : "Set by the device",
             kDeviceRate}};
        for (uint32_t r : inputRates(_plugin.audioSetup())) rates.emplace_back(std::to_string(r) + " Hz", static_cast<int>(r));
        Row rate = popup(
            "Sample rate", std::move(rates), [p] { return p->audioSetup().sampleRate; },
            [this](int v) {
                auto s = _plugin.audioSetup();
                s.sampleRate = v;
                applyToDevice(s);
            },
            "A rate chosen here is set on the input device, for every app that uses it. Set by the device: the "
            "app follows the rate the device has.");
        rate.enabled = [devicesUsed, channelCount] { return devicesUsed() && channelCount > 0; };
        rate.visible = appOnly;
        f.push_back(std::move(rate));

        Row reset = button("Reset to System Default", [this] { apply({}); },
                           "The input device chosen in System Settings > Sound, channels 1/2.");
        reset.enabled = devicesUsed;
        reset.visible = appOnly;
        f.push_back(std::move(reset));

        // Kathos Suite's panels share these, so they are here instead of on
        // each panel's tab.
        if (_plugin.hasPanels()) kathos::editor::addInputSection(f, _plugin);
        addPanelsSection(f);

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

    // A checkbox per panel, hidden ones too: a panel's tab is only there
    // while it is shown.
    void addPanelsSection(Form& f) const {
        const auto panels = _editor.panels();
        if (panels.empty()) return;
        f.push_back(section("Panels"));
        Editor* e = &_editor;
        for (size_t i = 0; i < panels.size(); ++i) {
            Row r = checkbox(panels[i].name, [e, i] { return e->panels()[i].shown; },
                             [e, i](bool v) { e->showPanel(i, v); }, panels[i].about);
            r.enabled = [e, i] {
                const auto now = e->panels();
                return !now[i].shown || std::count_if(now.begin(), now.end(), [](const auto& p) { return p.shown; }) > 1;
            };
            f.push_back(std::move(r));
        }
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

    // Reopen the audio with `s`, then show the rates and channels of the
    // device now chosen.
    void apply(PluginBase::AudioSetup s) {
        const std::vector<uint32_t> rates = inputRates(s);
        if (std::find(rates.begin(), rates.end(), static_cast<uint32_t>(s.sampleRate)) == rates.end()) {
            s.sampleRate = kDeviceRate;
        }
        _plugin.setAudioSetup(s);
        showWhenApplied(20);
    }

    // For its channels and rate. When the device has gone since the form was
    // built there is none to set them on, and `s` would open the default.
    void applyToDevice(const PluginBase::AudioSetup& s) {
        if (chosenInput(s) != nullptr) apply(s);
        else showWhenApplied(0);
    }

    // The app reopens its audio a moment later, at most a few seconds. Never
    // before the control that called this has finished with its row.
    void showWhenApplied(int tries) {
        __weak KathosSettingsPanel* panel = _panel;
        std::weak_ptr<int> alive = _alive;
        AppSettingsPage* page = this;
        dispatch_after(dispatch_time(DISPATCH_TIME_NOW, 100 * NSEC_PER_MSEC), dispatch_get_main_queue(), ^{
            if (alive.expired() || panel == nil || panel.hidden) return;
            if (tries > 0 && page->_plugin.audioRequestPending()) {
                page->showWhenApplied(tries - 1);
            } else {
                page->prepare();
            }
        });
    }

    PluginBase& _plugin;
    Editor& _editor;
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
