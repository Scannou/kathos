//
//  PictureView.h
//  kathos-render
//
//  A view of the system that shows a picture drawn through Canvas.h, in two
//  layers: a still one, drawn again only when the settings, the size or the
//  appearance change, and over it a live one for what moves. One
//  implementation per system, chosen by the build. Main thread only.
//

#pragma once

#include "kathos/render/Canvas.h"

#include <memory>

namespace kathos::ui {

// What a PictureView shows. `dark`: the view's appearance is a dark one.
class LayeredPicture {
public:
    virtual void drawStill(Canvas& canvas, Size size, bool dark) = 0;
    virtual void drawLive(Canvas& canvas, Size size, bool dark) = 0;

protected:
    ~LayeredPicture() = default;
};

class PictureView {
public:
    // `picture` stays as long as the view.
    PictureView(LayeredPicture& picture, Size size);
    ~PictureView();
    PictureView(const PictureView&) = delete;
    PictureView& operator=(const PictureView&) = delete;

    // Draw both layers again, or only the live one, at the next frame.
    void redraw();
    void redrawLive();

    // The system's view, for EditorShell: on the Mac a KathosAnimatedView*.
    void* native() const;

private:
    struct Native;
    std::unique_ptr<Native> _native;
};

} // namespace kathos::ui
