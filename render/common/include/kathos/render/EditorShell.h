//
//  EditorShell.h
//  kathos-render
//
//  The system's side of an analyzer's editor: the analyzer's view in the
//  host's window with the toolbar, the right-click menu, the resize grip, the
//  settings and the dialogs round it. The editor is its client and stays plain
//  C++. One implementation per system, chosen by the build. Main thread only.
//

#pragma once

#include "kathos/render/Canvas.h"
#include "kathos/render/Form.h"
#include "kathos/render/Menu.h"
#include "kathos/render/PresetSource.h"

#include <cstdint>
#include <memory>
#include <string>

namespace kathos::ui {

// What the shell asks of an editor.
class EditorClient {
public:
    // The settings page, built each time it opens, and what to do after an
    // edit in one of its rows.
    virtual Form buildForm() = 0;
    virtual void formEdited() = 0;
    virtual PresetSource presetSource() = 0;
    // The editor's own items at the end of the right-click menu.
    virtual Menu menuItems() = 0;
    virtual bool isFrozen() const = 0;
    virtual void toggleFreeze() = 0;
    // The grip was dragged: ask the host for this size. False if refused.
    virtual bool requestResize(Size size) = 0;
    // Once per display refresh while the editor is on screen; `now` in seconds.
    virtual void frame(double now) = 0;

protected:
    ~EditorClient() = default;
};

// For the settings header and the About dialog.
struct EditorInfo {
    std::string title;         // the plugin's name after the brand ("Analyzer")
    std::string version;       // "0.1.0"
    std::string description;   // one line
    std::string url;           // project page
};

class EditorShell {
public:
    // `content` is the analyzer's view, as PictureView::native() gives it.
    EditorShell(EditorClient& client, void* content, Size size, const EditorInfo& info);
    // Everything goes, an open menu and dialogs too, and nothing calls the
    // client after this.
    ~EditorShell();
    EditorShell(const EditorShell&) = delete;
    EditorShell& operator=(const EditorShell&) = delete;

    // As kathos::Editor has them.
    bool attach(void* parent);
    void setSize(Size size);
    void setScale(double scale);
    void setVisible(bool visible);
    void* view() const;
    void* settingsWindow() const;
    void showAbout();

    // The settings or a parameter changed outside the settings page: if it is
    // open, it shows them.
    void reloadSettings();
    // Every frame: show whether the picture is frozen, and keep it on whole
    // pixels wherever the host has moved the editor.
    void refresh();

    // The theme's main color per appearance (ARGB), which the brand takes.
    void setBrand(uint32_t light, uint32_t dark);
    // kathos::Appearance: follow the system, or light or dark.
    void setAppearance(int appearance);
    // Distance of the toolbar from the right edge.
    double toolbarInsetRight() const;
    void setToolbarInsetRight(double inset);

    // For SuiteShell on the same system: on Windows an EditorWindow*, on the Mac
    // as view().
    void* system() const;

private:
    struct Native;
    std::unique_ptr<Native> _native;
};

} // namespace kathos::ui
