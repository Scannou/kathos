//
//  PictureView.h
//  kathos-render
//
//  A view of the system that shows a picture drawn through Canvas.h, in
//  layers: a still one, drawn again only when the settings, the size or the
//  appearance change, over it a live one for what moves, and over that, if
//  asked for, a still one again. One implementation per system, chosen by the
//  build. Main thread only.
//

#pragma once

#include "kathos/render/Canvas.h"
#include "kathos/render/TimeAxis.h"

#include <memory>
#include <optional>
#include <utility>

namespace kathos::ui {

// What a PictureView shows. `dark`: the view's appearance is a dark one.
class LayeredPicture {
public:
    virtual void drawStill(Canvas& canvas, Size size, bool dark) = 0;
    virtual void drawLive(Canvas& canvas, Size size, bool dark) = 0;
    virtual void drawOverlay(Canvas& canvas, Size size, bool dark) { (void)canvas; (void)size; (void)dark; }

    // The mouse button went down at `at`. Returns whether that did something.
    virtual bool press(Point at) { (void)at; return false; }
    // Where the mouse can take hold of something and move it left and right (or
    // up and down), empty for nothing. A press there is followed by drag() until
    // the button is up.
    virtual Rect dragArea() const { return {}; }
    virtual bool dragsUpDown() const { return false; }
    virtual void drag(Point at) { (void)at; }
    // How far its middle can go along its axis: for Kathos Suite, where it can move
    // together with the dividers between panels.
    virtual std::pair<double, double> dragRange() const { return {0.0, 0.0}; }
    // With Options::hover: where the mouse is over the picture, nowhere once it
    // has left.
    virtual void hover(std::optional<Point> at) { (void)at; }

protected:
    ~LayeredPicture() = default;
};

class PictureView {
public:
    enum class Mouse {
        Unused,
        Clicks,   // parts of the picture take a press, in an inactive window too
        Owned,    // the same, and a press never drags the window
    };
    struct Options {
        bool overlay = false;
        Mouse mouse = Mouse::Unused;
        bool hover = false;   // the picture follows the mouse: hover()
    };

    // `picture` stays as long as the view.
    PictureView(LayeredPicture& picture, Size size, Options options);
    ~PictureView();
    PictureView(const PictureView&) = delete;
    PictureView& operator=(const PictureView&) = delete;

    // Draw every layer again at the next frame, or the still ones, or the
    // live one.
    void redraw();
    void redrawStill();
    void redrawLive();

    Size size() const;
    // Where the editor's hover toolbar is, empty while hidden.
    Rect toolbar() const;
    // The time axis this view is to line up with, if there is one.
    std::optional<TimeAxis> timeAxis() const;

    // The system's view, for EditorShell: on the Mac a KathosAnimatedView*.
    void* native() const;

private:
    struct Native;
    std::unique_ptr<Native> _native;
};

} // namespace kathos::ui
