//
//  Editor.h
//  kathos-plugin-common
//
//  The plugin's GUI as PluginBase sees it: a platform view that exists while
//  the host shows the editor. Every call arrives on the main thread.
//

#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace kathos {

namespace ui {
class EditorShell;
}

// A panel of an editor that has several (Kathos Suite).
struct EditorPanel {
    const char* name;
    const char* about;   // what it shows, in a few words
    bool shown;
};

class Editor {
public:
    virtual ~Editor() = default;

    // Embed the editor in the host's window: `parent` is an NSView*, or an HWND.
    virtual bool attach(void* parent) = 0;
    // New size in points: whole pixels, which can be parts of a point.
    virtual void setSize(double width, double height) = 0;
    // Pixels per point, where hosts size editors in pixels (Platform.h).
    virtual void setScale(double scale) { (void)scale; }
    virtual void setVisible(bool visible) = 0;
    // The editor's top view: an NSView* (the analyzers': a KathosEditorRootView)
    // or an HWND.
    virtual void* view() const = 0;
    // The system's side of an analyzer's editor, for Kathos Suite to make it one
    // of its panels; null for others.
    virtual ui::EditorShell* shell() { return nullptr; }
    // The plugin's settings were replaced (state loaded, preset applied):
    // re-read them.
    virtual void settingsChanged() {}
    // The window the editor's settings open in, a KathosSettingsWindow* (made
    // if need be); nullptr if it has none. The standalone apps add their
    // General page to it.
    virtual void* settingsWindow() { return nullptr; }
    // The panels, shown or not, for the General page to switch; none for an
    // editor without any.
    virtual std::vector<EditorPanel> panels() const { return {}; }
    // Show or hide panels()[index], after the current event. The last panel
    // shown stays.
    virtual void showPanel(size_t index, bool shown) { (void)index; (void)shown; }
    // Show the plugin's About dialog. The standalone apps' app menu item
    // "About <app>" calls it.
    virtual void showAbout() {}
};

// Editor size in points.
struct EditorSizeLimits {
    uint32_t defaultWidth = 420;
    uint32_t defaultHeight = 460;
    uint32_t minWidth = 160;
    uint32_t minHeight = 160;
    uint32_t maxWidth = 4096;
    uint32_t maxHeight = 4096;
};

} // namespace kathos
