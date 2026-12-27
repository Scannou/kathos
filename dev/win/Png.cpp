//
//  Png.cpp
//  dev
//

#include "Png.h"

#include <wincodec.h>
#include <wrl/client.h>

#include <cstdio>
#include <stdexcept>

using Microsoft::WRL::ComPtr;

namespace pictures {

void check(HRESULT result, const char* what) {
    if (SUCCEEDED(result)) return;
    char text[160];
    std::snprintf(text, sizeof text, "%s: 0x%08lx", what, static_cast<unsigned long>(result));
    throw std::runtime_error(text);
}

void savePng(const Pixels& pixels, const std::filesystem::path& path) {
    ComPtr<IWICImagingFactory> wic;
    check(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic)), "WICImagingFactory");
    ComPtr<IWICBitmap> bitmap;
    check(wic->CreateBitmapFromMemory(pixels.width, pixels.height, GUID_WICPixelFormat32bppPBGRA, pixels.pitch,
                                      pixels.pitch * pixels.height, const_cast<BYTE*>(pixels.data), &bitmap),
          "CreateBitmapFromMemory");
    ComPtr<IWICStream> stream;
    ComPtr<IWICBitmapEncoder> encoder;
    ComPtr<IWICBitmapFrameEncode> frame;
    check(wic->CreateStream(&stream), "CreateStream");
    check(stream->InitializeFromFilename(path.wstring().c_str(), GENERIC_WRITE), "InitializeFromFilename");
    check(wic->CreateEncoder(GUID_ContainerFormatPng, nullptr, &encoder), "CreateEncoder");
    check(encoder->Initialize(stream.Get(), WICBitmapEncoderNoCache), "Initialize");
    check(encoder->CreateNewFrame(&frame, nullptr), "CreateNewFrame");
    check(frame->Initialize(nullptr), "Initialize frame");
    check(frame->SetSize(pixels.width, pixels.height), "SetSize");
    WICPixelFormatGUID format = GUID_WICPixelFormat32bppBGRA;
    check(frame->SetPixelFormat(&format), "SetPixelFormat");
    // Converts to what the frame takes, not premultiplied.
    check(frame->WriteSource(bitmap.Get(), nullptr), "WriteSource");
    check(frame->Commit(), "Commit frame");
    check(encoder->Commit(), "Commit");
}

} // namespace pictures
