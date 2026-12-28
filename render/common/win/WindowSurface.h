//
//  WindowSurface.h
//  kathos-render
//
//  What a window shows, drawn with Direct2D on the graphics card.
//

#pragma once

#include "GraphicsDevice.h"

#include <memory>
#include <optional>

namespace kathos::ui {

class WindowSurface {
public:
    enum class Kind {
        Animated,           // drawn every frame
        WithChildWindows,   // the system's fields and buttons over the drawing
    };
    WindowSurface(HWND window, Kind kind) : _window(window), _kind(kind) {}
    ~WindowSurface() { drop(); }
    WindowSurface(const WindowSurface&) = delete;
    WindowSurface& operator=(const WindowSurface&) = delete;

    // Ready to be drawn into at this size in pixels. False when it cannot be, for
    // now or for good.
    bool prepare(UINT width, UINT height);

    // While prepared: the context to draw with, and the canvas on it.
    ID2D1DeviceContext* context() const { return _context.Get(); }
    CanvasTarget& canvas() { return *_canvas; }
    GraphicsDevice& device() const { return *_device; }
    // Changes when all that was made with these has to be made again.
    int generation() const { return _generation; }

    // Have what is drawn from here on go to the window, and show it. Between the
    // two: canvas().begin() and end(), whose result show() takes.
    void drawToWindow() { _context->SetTarget(_image.Get()); }
    // False when it was lost on the way and has to be drawn again.
    bool show(HRESULT drawn);
    // The card may still be at an earlier picture: the last one then waits, as
    // nothing here waits for the card. Try again; false while it is still
    // waiting, and no other should be drawn.
    bool catchUp();
    // A drawing pass somewhere else ended with `result`.
    void check(HRESULT result);

private:
    void drop();
    bool makeImage();
    bool present();

    HWND _window;
    Kind _kind;
    std::shared_ptr<GraphicsDevice> _device;
    ComPtr<ID2D1DeviceContext> _context;
    std::optional<CanvasTarget> _canvas;
    ComPtr<IDXGISwapChain1> _chain;
    ComPtr<ID2D1Bitmap1> _image;   // the swap chain's, as a target
    UINT _width = 0, _height = 0;
    bool _waiting = false;         // a picture is drawn and not shown yet
    int _generation = 0;
};

} // namespace kathos::ui
