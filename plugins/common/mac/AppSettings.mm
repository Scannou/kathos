//
//  AppSettings.mm
//  kathos-plugin-common
//
//  Compiled into each plugin, beside its editor: it uses the render
//  library's Objective-C classes, whose names differ per plugin.
//

#include "kathos/plugin/AppSettings.h"

#include "kathos/plugin/Editor.h"
#include "kathos/plugin/GeneralForm.h"
#include "kathos/plugin/PluginBase.h"

#import <kathos/render/Menus.h>
#import <kathos/render/SettingsPanel.h>
#import <kathos/render/SettingsWindow.h>

#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace kathos {

namespace {

using namespace kathos::ui;

class AppSettingsPage final : public AppSettings {
public:
    AppSettingsPage(PluginBase& plugin, Editor& editor)
        : _plugin(plugin), _form(plugin, editor, [this](double seconds, std::function<void()> work) {
              std::weak_ptr<int> alive = _alive;
              const auto delay = static_cast<int64_t>(seconds * NSEC_PER_SEC);
              dispatch_after(dispatch_time(DISPATCH_TIME_NOW, delay), dispatch_get_main_queue(), ^{
                  if (!alive.expired()) work();
              });
          }) {
        AppSettingsPage* self = this;
        _form.onChanged = [self] {
            if (!self->_panel.hidden) self->prepare();
        };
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
        [_panel setForm:_form.build()];
        _panel.appearance = _editorView.appearance;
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
    GeneralForm _form;
    std::shared_ptr<int> _alive = std::make_shared<int>(0);
};

} // namespace

std::unique_ptr<AppSettings> makeAppSettings(PluginBase& plugin, Editor& editor) {
    if (editor.settingsWindow() == nullptr) return nullptr;
    return std::make_unique<AppSettingsPage>(plugin, editor);
}

} // namespace kathos
