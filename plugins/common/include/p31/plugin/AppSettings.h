//
//  AppSettings.h
//  p31-plugin-common
//
//  The standalone apps' General settings: the audio devices (what the app's
//  own Audio/MIDI Settings window offers), the source, the window's title
//  bar and whether it stays on top, as the first tab of the editor's settings window. The app
//  menu's Settings… item opens it there.
//

#pragma once

#include <memory>

namespace p31 {

class Editor;
class PluginBase;

class AppSettings {
public:
    virtual ~AppSettings() = default;
    // Bring the settings window up on the General tab.
    virtual void show() = 0;
    // Re-read the values (state loaded), the window's level too.
    virtual void reload() = 0;
    // Put the window above other apps' windows, or back among them, as the
    // plugin's Keep on top says.
    virtual void applyWindow() = 0;
};

// Main thread, while `editor` exists; the page goes with the returned
// object. Defined in AppSettings.mm, which every plugin compiles with its
// editor.
std::unique_ptr<AppSettings> makeAppSettings(PluginBase& plugin, Editor& editor);

} // namespace p31
