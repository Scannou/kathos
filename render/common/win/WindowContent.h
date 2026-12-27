//
//  WindowContent.h
//  kathos-render
//
//  An analyzer's view as EditorShell shows it on Windows, where an editor is
//  one window: a part of that window, which the shell gives its place, its
//  turn to draw and the mouse. What a view's native() returns.
//

#pragma once

#include "WindowSurface.h"

#include "kathos/render/Canvas.h"

#include <optional>

namespace kathos::ui {

class WindowContent {
public:
    // Its size in points, the pixels per point, and whether the appearance is
    // dark.
    struct Frame {
        Size size;
        double scale = 1.0;
        bool dark = true;

        bool operator==(const Frame& o) const {
            return size.w == o.size.w && size.h == o.size.h && scale == o.scale && dark == o.dark;
        }
    };

    virtual void place(const Frame& frame) = 0;
    // Where the editor's toolbar covers it, empty while hidden.
    virtual void setToolbar(const Rect& toolbar) = 0;
    // Something changed since it was last drawn.
    virtual bool needsDrawing() const = 0;
    // What it draws beside the window, before draw().
    virtual void prepare(WindowSurface& surface) = 0;
    // Into the window, between canvas().begin() and end().
    virtual void draw(WindowSurface& surface) = 0;

    // The left button went down at `at`. Returns whether it is to hear of drag()
    // and release() too.
    virtual bool press(Point at) = 0;
    virtual void drag(Point at) { (void)at; }
    virtual void release() {}
    // Where the mouse is with no button down, or that it has left.
    virtual void hover(std::optional<Point> at) { (void)at; }

protected:
    ~WindowContent() = default;
};

} // namespace kathos::ui
