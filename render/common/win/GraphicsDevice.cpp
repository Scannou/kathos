//
//  GraphicsDevice.cpp
//  kathos-render
//

#include "GraphicsDevice.h"

namespace kathos::ui {

namespace {

// Trying takes long, and windows ask on every frame, on the host's main thread.
constexpr ULONGLONG kTryAgainMilliseconds = 1000;
ULONGLONG tryAgainAt = 0;

} // namespace

std::shared_ptr<GraphicsDevice> GraphicsDevice::shared() {
    static std::weak_ptr<GraphicsDevice> inUse;
    std::shared_ptr<GraphicsDevice> device = inUse.lock();
    if (!device || device->_lost) {
        if (GetTickCount64() < tryAgainAt) return nullptr;
        device = make();
        inUse = device;
        if (!device) tryAgainAt = GetTickCount64() + kTryAgainMilliseconds;
    }
    return device;
}

void GraphicsDevice::useless() {
    _lost = true;
    tryAgainAt = GetTickCount64() + kTryAgainMilliseconds;
}

std::shared_ptr<GraphicsDevice> GraphicsDevice::make() {
    const std::shared_ptr<GraphicsDevice> made(new GraphicsDevice);
    for (const D3D_DRIVER_TYPE type : {D3D_DRIVER_TYPE_HARDWARE, D3D_DRIVER_TYPE_WARP}) {
        ComPtr<IDXGIDevice1> dxgi;
        ComPtr<IDXGIAdapter> adapter;
        if (FAILED(D3D11CreateDevice(nullptr, type, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT, nullptr, 0,
                                     D3D11_SDK_VERSION, made->_d3d.ReleaseAndGetAddressOf(), nullptr, nullptr)) ||
            FAILED(made->_d3d.As(&dxgi)) || FAILED(dxgi->GetAdapter(&adapter)) ||
            FAILED(adapter->GetParent(__uuidof(IDXGIFactory2),
                                      reinterpret_cast<void**>(made->_dxgi.ReleaseAndGetAddressOf()))) ||
            !d2dFactory() || FAILED(d2dFactory()->CreateDevice(dxgi.Get(), made->_d2d.ReleaseAndGetAddressOf()))) {
            continue;
        }
        // As many as there can be. The limit counts the frames of every window
        // together, and one that reaches it stops the thread. None piles up:
        // each window draws once per refresh, and a new frame replaces one that
        // still waits to be shown.
        dxgi->SetMaximumFrameLatency(16);
        return made;
    }
    return nullptr;
}

void GraphicsDevice::lost() { _lost = true; }

ComPtr<ID2D1DeviceContext> GraphicsDevice::makeContext() const {
    ComPtr<ID2D1DeviceContext> context;
    _d2d->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE, &context);
    return context;
}

ComPtr<IDXGISwapChain1> GraphicsDevice::makeSwapChain(HWND window, UINT width, UINT height, bool copied) const {
    DXGI_SWAP_CHAIN_DESC1 wanted{};
    wanted.Width = width;
    wanted.Height = height;
    wanted.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    wanted.SampleDesc.Count = 1;
    wanted.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    // One on screen, one waiting and one to draw into.
    wanted.BufferCount = copied ? 2 : 3;
    wanted.Scaling = copied ? DXGI_SCALING_STRETCH : DXGI_SCALING_NONE;
    wanted.SwapEffect = copied ? DXGI_SWAP_EFFECT_SEQUENTIAL : DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL;
    wanted.AlphaMode = DXGI_ALPHA_MODE_IGNORE;
    ComPtr<IDXGISwapChain1> made;
    if (FAILED(_dxgi->CreateSwapChainForHwnd(_d3d.Get(), window, &wanted, nullptr, nullptr, &made))) return nullptr;
    // Alt+Enter is the host's.
    _dxgi->MakeWindowAssociation(window, DXGI_MWA_NO_WINDOW_CHANGES | DXGI_MWA_NO_ALT_ENTER);
    return made;
}

void GraphicsDevice::flush() const {
    ComPtr<ID3D11DeviceContext> context;
    _d3d->GetImmediateContext(&context);
    context->ClearState();
    context->Flush();
}

} // namespace kathos::ui
