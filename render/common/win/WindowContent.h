//
//  WindowContent.h
//  kathos-render
//
//  An analyzer's view as EditorShell shows it on Windows, where an editor is
//  one window: a part of that window, which the shell gives its place, its
//  turn to draw and the mouse. What a view's native() returns.
//

#pragma once

#include "RightEdge.h"
#include "WindowSurface.h"

#include "kathos/render/Canvas.h"
#include "kathos/render/TimeAxis.h"

#include <functional>
#include <memory>
#include <optional>
#include <utility>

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
    // Whether a press at `at` takes hold of something that moves left and right,
    // or up and down.
    virtual bool draggedAt(Point at) const { (void)at; return false; }
    virtual bool dragsUpDown() const { return false; }
    // Where that is, empty for nothing, and how far its middle can go: for Kathos
    // Suite, which moves it along with the dividers between its panels.
    virtual Rect innerDivider() const { return {}; }
    virtual std::pair<double, double> innerDividerRange() const { return {0.0, 0.0}; }
    // Where the mouse is with no button down, or that it has left.
    virtual void hover(std::optional<Point> at) { (void)at; }

    // --- Lined up with other panels, in Kathos Suite ---

    // The column this one's plot ends with; null on its own.
    void setRightEdge(std::shared_ptr<RightEdge> edge);
    // Before a frame: the room others need has changed.
    void followAlignment();
    // Another panel's time axis to line one's own up with, in this one's
    // coordinates; not set on its own.
    std::function<std::optional<TimeAxis>()> timeAxis;
    // This one's own, for others: its plot, while time runs sideways in it
    // towards the right, its speed in points per second and its delay (TimeAxis).
    struct TimePlot {
        Rect plot;
        double pointsPerSecond = 0.0;
        double delay = 0.0;
    };
    virtual std::optional<TimePlot> timePlot() const { return std::nullopt; }
    // Gone with this one: for others that keep a way to it.
    std::weak_ptr<const void> life() const { return _life; }

protected:
    ~WindowContent();
    // Room to leave right of the plot when the picture itself needs `natural`.
    double rightInset(double natural);
    // That may be another now: lay out again.
    virtual void alignmentChanged() {}

private:
    friend class RightEdge;
    std::shared_ptr<RightEdge> _rightEdge;
    std::shared_ptr<const void> _life = std::make_shared<int>(0);
    bool _alignmentIsNew = false;
};

} // namespace kathos::ui
