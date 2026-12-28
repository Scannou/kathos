//
//  AppSettings.cpp
//  kathos-plugin-common
//
//  The General settings tab of Kathos Suite, with what its panels share. There
//  are no standalone apps for Windows yet, whose devices and window it would
//  show too. Compiled into each plugin, beside its editor, as on the Mac.
//

#include "kathos/plugin/AppSettings.h"

#include "kathos/plugin/Editor.h"
#include "kathos/plugin/EditorSupport.h"
#include "kathos/plugin/PluginBase.h"

#include <SettingsTabs.h>

namespace kathos {

namespace {

class GeneralPage final : public AppSettings {
public:
    GeneralPage(PluginBase& plugin, Editor& editor)
        : _plugin(plugin), _editor(editor), _tabs(*static_cast<ui::SettingsTabs*>(editor.settingsWindow())),
          _page(_tabs.host(), "General", KATHOS_VERSION) {
        _tabs.add(_page, "General", -1, [this] { _page.setForm(buildForm()); }, [] { return ui::systemIsDark(); });
    }
    ~GeneralPage() override { _tabs.remove(_page); }

    void show() override { _tabs.show(_page, static_cast<HWND>(_editor.view())); }
    void reload() override {
        if (_tabs.isShowing(_page)) _page.reload();
    }
    void applyWindow() override {}

private:
    ui::Form buildForm() {
        ui::Form f;
        editor::addInputSection(f, _plugin);
        editor::addPanelsSection(f, _editor);
        return f;
    }

    PluginBase& _plugin;
    Editor& _editor;
    ui::SettingsTabs& _tabs;
    ui::SettingsPage _page;
};

} // namespace

std::unique_ptr<AppSettings> makeAppSettings(PluginBase& plugin, Editor& editor) {
    if (!editor.settingsWindow()) return nullptr;
    return std::make_unique<GeneralPage>(plugin, editor);
}

} // namespace kathos
