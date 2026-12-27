//
//  Png.h
//  dev
//
//  Pictures as PNG files, for the tools that run on Windows. COM must be
//  initialized.
//

#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <filesystem>

namespace pictures {

// Throws what went wrong as a std::runtime_error.
void check(HRESULT result, const char* what);

// Premultiplied BGRA, the top row first, rows `pitch` bytes apart.
struct Pixels {
    UINT width = 0, height = 0, pitch = 0;
    const BYTE* data = nullptr;
};
void savePng(const Pixels& pixels, const std::filesystem::path& path);

} // namespace pictures
