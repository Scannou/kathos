//
//  CachedLayer.cpp
//  kathos-render
//

#include "CachedLayer.h"

#include <cmath>

namespace kathos::ui {

void CachedLayer::update(WindowSurface& surface, const WindowContent::Frame& frame, const std::function<void(Canvas&)>& draw) {
    const D2D1_SIZE_U pixels{static_cast<UINT32>(std::lround(frame.size.w * frame.scale)),
                             static_cast<UINT32>(std::lround(frame.size.h * frame.scale))};
    if (_generation != surface.generation() || pixels.width != _pixels.width || pixels.height != _pixels.height) _image.Reset();
    if (_image && !_changed) return;
    ID2D1DeviceContext* context = surface.context();
    if (!_image) {
        D2D1_BITMAP_PROPERTIES1 properties{};
        properties.pixelFormat = {DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED};
        properties.dpiX = properties.dpiY = static_cast<float>(96.0 * frame.scale);
        properties.bitmapOptions = D2D1_BITMAP_OPTIONS_TARGET;
        if (FAILED(context->CreateBitmap(pixels, nullptr, 0, properties, &_image))) return;
        _pixels = pixels;
        _generation = surface.generation();
    }
    context->SetTarget(_image.Get());
    surface.canvas().begin(frame.size.h, frame.scale, _up);
    context->Clear(D2D1_COLOR_F{0, 0, 0, 0});
    {
        Canvas canvas(&surface.canvas());
        draw(canvas);
    }
    surface.check(surface.canvas().end());
    context->SetTarget(nullptr);
    _changed = false;
}

void CachedLayer::show(WindowSurface& surface) const {
    if (!_image) return;
    const D2D1_SIZE_F size = _image->GetSize();
    const D2D1_RECT_F all{0.0f, 0.0f, size.width, size.height};
    surface.context()->DrawBitmap(_image.Get(), &all, 1.0f, D2D1_INTERPOLATION_MODE_NEAREST_NEIGHBOR);
}

} // namespace kathos::ui
