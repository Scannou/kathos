//
//  WindowSurface.cpp
//  kathos-render
//

#include "WindowSurface.h"

#include "System.h"

namespace kathos::ui {

bool WindowSurface::prepare(UINT width, UINT height) {
    if (width == 0 || height == 0) return false;
    // Another editor may have been the one to notice.
    if (_device && _device->isLost()) drop();
    if (!_device) {
        _device = GraphicsDevice::shared();
        if (!_device) return false;
        ++_generation;
        _context = _device->makeContext();
        if (!_context) {
            _device->useless();
            drop();
            return false;
        }
        _canvas.emplace(_context);
    }
    if (_chain && width == _width && height == _height) return true;

    _context->SetTarget(nullptr);
    _image.Reset();
    _waiting = false;
    if (_chain) {
        _device->flush();
        check(_chain->ResizeBuffers(0, width, height, DXGI_FORMAT_UNKNOWN, 0));
    } else {
        // An app's own window too. Pictures handed over whole can go to the screen
        // past the desktop, as a game's do: with a variable refresh rate the screen
        // then changes over to it, and some go black for seconds. A plugin is a
        // part of its host's window, where that does not happen.
        const bool copied = _kind == Kind::WithChildWindows || inApp();
        _chain = _device->makeSwapChain(_window, width, height, copied);
    }
    if (!_chain || !makeImage()) {
        _chain.Reset();
        return false;
    }
    _width = width;
    _height = height;
    return true;
}

bool WindowSurface::makeImage() {
    ComPtr<IDXGISurface> surface;
    if (FAILED(_chain->GetBuffer(0, __uuidof(IDXGISurface), reinterpret_cast<void**>(surface.GetAddressOf())))) return false;
    D2D1_BITMAP_PROPERTIES1 properties{};
    properties.pixelFormat = {DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_IGNORE};
    properties.dpiX = properties.dpiY = 96.0f;
    properties.bitmapOptions = D2D1_BITMAP_OPTIONS_TARGET | D2D1_BITMAP_OPTIONS_CANNOT_DRAW;
    return SUCCEEDED(_context->CreateBitmapFromDxgiSurface(surface.Get(), &properties, &_image));
}

bool WindowSurface::finish(HRESULT drawn) {
    _context->SetTarget(nullptr);
    check(drawn);
    _waiting = SUCCEEDED(drawn);
    return _waiting;
}

// Whoever draws keeps to the screen's pace (FrameClock); this is the host's main
// thread, which is never to stop here.
bool WindowSurface::show() {
    if (!_waiting) return true;
    const HRESULT shown = _chain->Present(0, DXGI_PRESENT_DO_NOT_WAIT);
    _waiting = shown == DXGI_ERROR_WAS_STILL_DRAWING;
    _failed = FAILED(shown) && !_waiting;
    check(shown);
    return !_waiting;
}

void WindowSurface::check(HRESULT result) {
    if (result == D2DERR_RECREATE_TARGET || result == DXGI_ERROR_DEVICE_REMOVED || result == DXGI_ERROR_DEVICE_RESET) {
        _device->lost();
    }
}

void WindowSurface::drop() {
    if (_context) _context->SetTarget(nullptr);
    _image.Reset();
    _chain.Reset();
    _waiting = false;
    _canvas.reset();
    _context.Reset();
    // A window takes a new swap chain only once the old one is really gone.
    if (_device && !_device->isLost()) _device->flush();
    _device.reset();
}

} // namespace kathos::ui
