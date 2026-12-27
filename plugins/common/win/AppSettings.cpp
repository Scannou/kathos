//
//  AppSettings.cpp
//  kathos-plugin-common
//
//  Compiled into each plugin, beside its editor, as on the Mac.
//

#include "kathos/plugin/AppSettings.h"

#include "kathos/plugin/Editor.h"
#include "kathos/plugin/GeneralForm.h"
#include "kathos/plugin/PluginBase.h"

#include <Dialogs.h>
#include <SettingsTabs.h>

#include <memory>
#include <string>
#include <utility>

namespace kathos {

namespace {

class AppSettingsPage final : public AppSettings {
public:
    AppSettingsPage(PluginBase& plugin, Editor& editor)
        : _plugin(plugin), _editor(editor), _tabs(*static_cast<ui::SettingsTabs*>(editor.settingsWindow())),
          _page(_tabs.host(), "General", KATHOS_VERSION),
          _form(plugin, editor, [this](double seconds, std::function<void()> work) { later(seconds, std::move(work)); }),
          _dialogs([] { return ui::Colour(ui::systemIsDark() ? 0xFF4CFF7Cu : 0xFF1B8A3Au); }, [] { return ui::systemIsDark(); }) {
        _form.onChanged = [this] {
            if (_tabs.isShowing(_page)) _page.setForm(_form.build());
        };
        _tabs.add(_page, "General", -1, [this] { _page.setForm(_form.build()); }, [] { return ui::systemIsDark(); });
        // In a host (Kathos Suite) the page holds only the shared values: the
        // window is the host's.
        if (!plugin.hasAppSettings()) return;
        // The editor is in its window once the app has attached it.
        later(0.0, [this] {
            applyWindow();
            tellMissingInput();
        });
    }
    ~AppSettingsPage() override { _tabs.remove(_page); }

    void show() override { _tabs.show(_page, editorWindow()); }

    void reload() override {
        applyWindow();
        if (_tabs.isShowing(_page)) _page.reload();
    }

    // The windows over it go with it: they are its own.
    void applyWindow() override {
        const HWND window = editorWindow();
        if (!_plugin.hasAppSettings() || !window) return;
        SetWindowPos(GetAncestor(window, GA_ROOT), _plugin.keepOnTop() ? HWND_TOPMOST : HWND_NOTOPMOST, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    }

private:
    HWND editorWindow() const { return static_cast<HWND>(_editor.view()); }

    void later(double seconds, std::function<void()> work) {
        ui::callLater(seconds, [alive = std::weak_ptr<int>(_alive), work = std::move(work)] {
            if (!alive.expired()) work();
        });
    }

    // The app started without the device it is to listen to. It opens no other,
    // so without a word the window would just stay empty.
    void tellMissingInput() {
        const std::string name = _plugin.missingAudioInput();
        if (name.empty()) return;
        _dialogs.show({"“" + name + "” is not connected",
                       "It is the input device chosen for this app, which gets no audio without it. Connect it and choose it in "
                       "the audio settings, or choose another device or source there.",
                       {"OK", "Audio Settings…"}},
                      editorWindow(), [this](size_t button, const std::string&) {
                          if (button == 1) show();
                      });
    }

    PluginBase& _plugin;
    Editor& _editor;
    ui::SettingsTabs& _tabs;
    ui::SettingsPage _page;
    GeneralForm _form;
    ui::Dialogs _dialogs;
    std::shared_ptr<int> _alive = std::make_shared<int>(0);
};

} // namespace

std::unique_ptr<AppSettings> makeAppSettings(PluginBase& plugin, Editor& editor) {
    if (!editor.settingsWindow()) return nullptr;
    return std::make_unique<AppSettingsPage>(plugin, editor);
}

} // namespace kathos
