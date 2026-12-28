//
//  CachedLayer.h
//  kathos-render
//
//  A part of a view's picture that is drawn once and then shown from the
//  graphics card until it changes.
//

#pragma once

#include "WindowContent.h"

#include <functional>

namespace kathos::ui {

class CachedLayer {
public:
    // `up`: the picture's y grows upwards.
    explicit CachedLayer(bool up) : _up(up) {}

    // It has to be drawn again.
    void change() { _changed = true; }
    bool changed() const { return _changed; }

    // Draw it if it changed: beside the window, in WindowContent::prepare().
    void update(WindowSurface& surface, const WindowContent::Frame& frame, const std::function<void(Canvas&)>& draw);
    // Into the window, in WindowContent::draw().
    void show(WindowSurface& surface) const;

private:
    const bool _up;
    ComPtr<ID2D1Bitmap1> _image;
    D2D1_SIZE_U _pixels{};
    int _generation = 0;   // of the surface the image was made with
    bool _changed = true;
};

} // namespace kathos::ui
