//
//  AppSettings.mm
//  p31-plugin-common
//
//  Compiled into each plugin, beside its editor: it uses the render
//  library's Objective-C classes, whose names differ per plugin.
//

#include "p31/plugin/AppSettings.h"

#include "p31/plugin/Editor.h"
#include "p31/plugin/EditorSupport.h"
#include "p31/plugin/PluginBase.h"

#import <p31/render/Menus.h>
#import <p31/render/SettingsPanel.h>
#import <p31/render/SettingsWindow.h>

#include <algorithm>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace p31 {

namespace {

using namespace p31::ui;

constexpr int kNoInput = -1;
// Tried in this order when the devices chosen do not offer the current rate.
constexpr uint32_t kPreferredRates[] = {48000, 44100};

class AppSettingsPage final : public AppSettings {
public:
    AppSettingsPage(PluginBase& plugin, Editor& editor) : _plugin(plugin) {
        _window = (__bridge P31SettingsWindow*)editor.settingsWindow();
        _editorView = (__bridge NSView*)editor.view();
        _panel = [[P31SettingsPanel alloc] initWithFrame:NSMakeRect(0, 0, 540, 600) title:@"General"];
        _panel.version = @"v" P31_VERSION;

        AppSettingsPage* page = this;
        P31SettingsWindow* window = _window;
        _panel.onDone = ^{ [window close]; };
        [_window addPage:_panel tabTitle:@"General" order:-1 prepare:^{ page->prepare(); }];
        // In a host (P31 Suite) the page holds only the shared input values:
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
            _aboutHandler = [P31MenuItem itemWithTitle:@"" handler:^{ target->showAbout(); }];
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
        _outputs = p->audioDevices(false);
        const auto devicesUsed = [p] { return p->inputSource() == PluginBase::SourceInput; };
        const auto appOnly = [p] { return p->hasAppSettings(); };

        Form f;
        f.push_back(section("Audio"));
        f.back().visible = appOnly;
        f.push_back(p31::editor::inputSourceRow(_plugin));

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

        std::vector<std::pair<std::string, int>> outputs;
        for (const auto& d : _outputs) outputs.emplace_back(d.name, static_cast<int>(d.id));
        Row out = popup(
            "Output device", std::move(outputs), [p] { return static_cast<int>(p->audioSetup().outputId); },
            [this](int v) {
                auto s = _plugin.audioSetup();
                s.outputId = static_cast<uint32_t>(v);
                s.useOutput = true;
                apply(s);
            },
            "Opened together with the input device, whose clock it provides. Nothing is played through it.");
        out.enabled = devicesUsed;
        out.visible = appOnly;
        f.push_back(std::move(out));

        std::vector<std::pair<std::string, int>> rates;
        for (uint32_t r : commonRates(_plugin.audioSetup())) rates.emplace_back(std::to_string(r) + " Hz", static_cast<int>(r));
        Row rate = popup(
            "Sample rate", std::move(rates), [p] { return p->audioSetup().sampleRate; },
            [this](int v) {
                auto s = _plugin.audioSetup();
                s.sampleRate = v;
                apply(s);
            },
            "Rates both devices offer.");
        rate.enabled = devicesUsed;
        rate.visible = appOnly;
        f.push_back(std::move(rate));

        Row reset = button("Reset to System Default", [this] { apply(_plugin.defaultAudioSetup()); },
                           "The input and output devices chosen in System Settings > Sound.");
        reset.enabled = devicesUsed;
        reset.visible = appOnly;
        f.push_back(std::move(reset));

        // P31 Suite's panels share these, so they are here instead of on
        // each panel's tab.
        if (_plugin.hasPanels()) p31::editor::addInputSection(f, _plugin);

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

    // Sample rates both devices of `s` offer (the output's alone without an input).
    std::vector<uint32_t> commonRates(const PluginBase::AudioSetup& s) const {
        const auto find = [](const std::vector<PluginBase::AudioDevice>& list, uint32_t id) {
            const auto it = std::find_if(list.begin(), list.end(), [id](const auto& d) { return d.id == id; });
            return it == list.end() ? nullptr : &*it;
        };
        const PluginBase::AudioDevice* out = find(_outputs, s.outputId);
        if (out == nullptr) return {};
        std::vector<uint32_t> rates = out->sampleRates;
        if (const PluginBase::AudioDevice* in = s.useInput ? find(_inputs, s.inputId) : nullptr) {
            std::erase_if(rates, [in](uint32_t r) {
                return std::find(in->sampleRates.begin(), in->sampleRates.end(), r) == in->sampleRates.end();
            });
        }
        std::sort(rates.begin(), rates.end());
        return rates;
    }

    // Reopen the audio with `s`, at a rate both devices offer, then show the
    // rates the devices now chosen have.
    void apply(PluginBase::AudioSetup s) {
        const std::vector<uint32_t> rates = commonRates(s);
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
        __weak P31SettingsPanel* panel = _panel;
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

    P31SettingsWindow* _window = nil;
    NSView* _editorView = nil;
    NSMenuItem* _aboutItem = nil;
    P31MenuItem* _aboutHandler = nil;   // the About item's target, which it does not retain
    P31SettingsPanel* _panel = nil;
    std::vector<PluginBase::AudioDevice> _inputs, _outputs;   // as the form lists them
    std::shared_ptr<int> _alive = std::make_shared<int>(0);
};

} // namespace

std::unique_ptr<AppSettings> makeAppSettings(PluginBase& plugin, Editor& editor) {
    if (editor.settingsWindow() == nullptr) return nullptr;
    return std::make_unique<AppSettingsPage>(plugin, editor);
}

} // namespace p31
