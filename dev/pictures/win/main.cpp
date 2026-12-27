//
//  main.cpp
//  kathos-samples
//
//  Draws the samples (Samples.h) with the Windows canvas and saves a PNG each,
//  at one and two pixels per point. In software, so that any machine gives the
//  same, one without a screen too.
//
//  kathos-samples <folder>
//

#include "../Samples.h"

#include <CanvasTarget.h>

#include <d3d11.h>
#include <wincodec.h>

#include <cmath>
#include <cstdio>
#include <filesystem>
#include <stdexcept>
#include <string>

using kathos::ui::Canvas;
using kathos::ui::CanvasTarget;
using kathos::ui::ComPtr;

namespace {

void check(HRESULT result, const char* what) {
    if (SUCCEEDED(result)) return;
    char text[160];
    std::snprintf(text, sizeof text, "%s: 0x%08lx", what, static_cast<unsigned long>(result));
    throw std::runtime_error(text);
}

ComPtr<ID2D1DeviceContext> makeContext() {
    ComPtr<ID3D11Device> d3d;
    check(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT, nullptr, 0,
                            D3D11_SDK_VERSION, &d3d, nullptr, nullptr),
          "D3D11CreateDevice");
    ComPtr<IDXGIDevice> dxgi;
    check(d3d.As(&dxgi), "IDXGIDevice");
    ComPtr<ID2D1Device> device;
    check(kathos::ui::d2dFactory()->CreateDevice(dxgi.Get(), &device), "CreateDevice");
    ComPtr<ID2D1DeviceContext> context;
    check(device->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE, &context), "CreateDeviceContext");
    return context;
}

ComPtr<ID2D1Bitmap1> makeBitmap(ID2D1DeviceContext* context, D2D1_SIZE_U size, D2D1_BITMAP_OPTIONS options) {
    D2D1_BITMAP_PROPERTIES1 properties{};
    properties.pixelFormat = {DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED};
    properties.dpiX = properties.dpiY = 96.0f;
    properties.bitmapOptions = options;
    ComPtr<ID2D1Bitmap1> bitmap;
    check(context->CreateBitmap(size, nullptr, 0, properties, &bitmap), "CreateBitmap");
    return bitmap;
}

void savePng(IWICImagingFactory* wic, ID2D1DeviceContext* context, ID2D1Bitmap1* drawn, const std::filesystem::path& path) {
    const D2D1_SIZE_U size = drawn->GetPixelSize();
    const ComPtr<ID2D1Bitmap1> copy =
        makeBitmap(context, size, D2D1_BITMAP_OPTIONS_CPU_READ | D2D1_BITMAP_OPTIONS_CANNOT_DRAW);
    check(copy->CopyFromBitmap(nullptr, drawn, nullptr), "CopyFromBitmap");
    D2D1_MAPPED_RECT pixels{};
    check(copy->Map(D2D1_MAP_OPTIONS_READ, &pixels), "Map");
    ComPtr<IWICBitmap> bitmap;
    const HRESULT read = wic->CreateBitmapFromMemory(size.width, size.height, GUID_WICPixelFormat32bppPBGRA, pixels.pitch,
                                                     pixels.pitch * size.height, pixels.bits, &bitmap);
    copy->Unmap();
    check(read, "CreateBitmapFromMemory");

    ComPtr<IWICStream> stream;
    ComPtr<IWICBitmapEncoder> encoder;
    ComPtr<IWICBitmapFrameEncode> frame;
    check(wic->CreateStream(&stream), "CreateStream");
    check(stream->InitializeFromFilename(path.wstring().c_str(), GENERIC_WRITE), "InitializeFromFilename");
    check(wic->CreateEncoder(GUID_ContainerFormatPng, nullptr, &encoder), "CreateEncoder");
    check(encoder->Initialize(stream.Get(), WICBitmapEncoderNoCache), "Initialize");
    check(encoder->CreateNewFrame(&frame, nullptr), "CreateNewFrame");
    check(frame->Initialize(nullptr), "Initialize frame");
    check(frame->SetSize(size.width, size.height), "SetSize");
    WICPixelFormatGUID format = GUID_WICPixelFormat32bppBGRA;
    check(frame->SetPixelFormat(&format), "SetPixelFormat");
    // Converts to what the frame takes, not premultiplied.
    check(frame->WriteSource(bitmap.Get(), nullptr), "WriteSource");
    check(frame->Commit(), "Commit frame");
    check(encoder->Commit(), "Commit");
}

void drawAll(const std::filesystem::path& folder) {
    ComPtr<IWICImagingFactory> wic;
    check(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic)), "WICImagingFactory");
    const ComPtr<ID2D1DeviceContext> context = makeContext();
    CanvasTarget target(context);
    int count = 0;
    pictures::samples([&](const pictures::Sample& sample) {
        for (int scale : {1, 2}) {
            const D2D1_SIZE_U size{static_cast<UINT32>(std::lround(sample.size.w * scale)),
                                   static_cast<UINT32>(std::lround(sample.size.h * scale))};
            const ComPtr<ID2D1Bitmap1> bitmap = makeBitmap(context.Get(), size, D2D1_BITMAP_OPTIONS_TARGET);
            context->SetTarget(bitmap.Get());
            target.begin(sample.size.h, scale, sample.up);
            context->Clear(D2D1_COLOR_F{0, 0, 0, 0});
            {
                Canvas canvas(&target);
                sample.draw(canvas);
            }
            check(target.end(), sample.name.c_str());
            context->SetTarget(nullptr);
            savePng(wic.Get(), context.Get(), bitmap.Get(), folder / (sample.name + "@" + std::to_string(scale) + "x.png"));
            ++count;
        }
    });
    std::printf("%d pictures in %s\n", count, folder.string().c_str());
}

} // namespace

int main(int argc, char* argv[]) {
    if (argc != 2) {
        std::fprintf(stderr, "usage: kathos-samples <folder>\n");
        return 2;
    }
    if (FAILED(CoInitializeEx(nullptr, COINIT_MULTITHREADED))) return 1;
    try {
        const std::filesystem::path folder(argv[1]);
        std::filesystem::create_directories(folder);
        drawAll(folder);
    } catch (const std::exception& e) {
        std::fprintf(stderr, "%s\n", e.what());
        return 1;
    }
    return 0;
}
