//
//  Page.h
//  kathos-render
//
//  What fills a window of its own beside the editor, on systems whose own
//  controls we do not use: the settings (SettingsPage.h) and the dialogs
//  (DialogPage.h). A page draws itself through the canvas and is told of the
//  mouse; what only the system can do it asks its host for. Plain C++, y grows
//  downwards.
//

#pragma once

#include "kathos/render/Canvas.h"
#include "kathos/render/Menu.h"

#include <cstdint>
#include <functional>
#include <optional>
#include <string>

namespace kathos::ui {

// The window a page is in. The functions given to it do not run once the page
// is gone.
class PageHost {
public:
    enum class Edit {
        Changed,   // something was typed
        Entered,   // and confirmed with Enter
        Left,      // or by clicking elsewhere
    };

    virtual void redraw() = 0;
    // Show the menu under `box` and run what is chosen.
    virtual void showMenu(const Menu& menu, const Rect& box) = 0;
    // Let the user type in `box`, starting with `text`, all of it selected.
    virtual void editText(const Rect& box, const std::string& text, bool number,
                          std::function<void(const std::string& text, Edit edit)> edited) = 0;
    // `argb` in Display P3, like all theme colours.
    virtual void pickColour(uint32_t argb, std::function<void(uint32_t)> picked) = 0;
    virtual void openLink(const std::string& url) = 0;
    // Close the window, after the current event.
    virtual void close() = 0;

protected:
    ~PageHost() = default;
};

class Page {
public:
    virtual ~Page() = default;

    virtual void setSize(Size size) = 0;
    // The window is up, with this size: typing can start.
    virtual void shown() {}
    virtual void draw(Canvas& canvas, bool dark) = 0;

    // The left button goes down, moves while down, and comes up.
    virtual void press(Point at) = 0;
    virtual void drag(Point at) { (void)at; }
    virtual void release(Point at) { (void)at; }
    // Where the mouse is with no button down, or that it has left.
    virtual void hover(std::optional<Point> at) = 0;
    // The mouse is over something that opens on a click, like a link.
    virtual bool overLink() const { return false; }
    // By so many points, down when positive.
    virtual void scroll(double points) { (void)points; }
    // Enter and Escape.
    virtual void accept() = 0;
    virtual void cancel() = 0;
};

} // namespace kathos::ui
