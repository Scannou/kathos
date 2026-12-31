//
//  GraphicsDevice.h
//  kathos-render
//
//  The graphics card as Direct3D and Direct2D see it, shared by every editor of
//  the plugin that is open. Main thread only.
//

#pragma once

#include "CanvasTarget.h"

#include <d3d11.h>
#include <dxgi1_2.h>

#include <memory>

namespace kathos::ui {

class GraphicsDevice {
public:
    // The one in use, or a new one: on the graphics card, else in software.
    // Null when Windows gives neither; it is asked again a second later.
    static std::shared_ptr<GraphicsDevice> shared();

    // The card went away (a driver update, a laptop changing cards). Everything
    // made from this device is of no use any more; shared() makes a new one.
    void lost();
    bool isLost() const { return _lost; }
    // It is there, but nothing can be drawn with it: lost, and no new one for a
    // second.
    void useless();

    ID3D11Device* d3d() const { return _d3d.Get(); }
    ComPtr<ID2D1DeviceContext> makeContext() const;
    // `copied`: a new picture is copied into the window, round its child
    // windows, instead of taking its place, which would cover them.
    ComPtr<IDXGISwapChain1> makeSwapChain(HWND window, UINT width, UINT height, bool copied) const;
    // What was drawn is still on its way to the card, and holds on to a swap
    // chain's images: let go of them.
    void flush() const;

private:
    GraphicsDevice() = default;
    static std::shared_ptr<GraphicsDevice> make();

    ComPtr<ID3D11Device> _d3d;
    ComPtr<ID2D1Device> _d2d;
    ComPtr<IDXGIFactory2> _dxgi;
    bool _lost = false;
};

} // namespace kathos::ui
