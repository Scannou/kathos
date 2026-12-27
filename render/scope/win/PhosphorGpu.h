//
//  PhosphorGpu.h
//  kathos-render
//
//  Kathos Vectorscope's afterglow on the graphics card with Direct3D: the
//  Mac's PhosphorGpu with the same shaders in HLSL. The image lives in a float
//  texture, one channel per band. Every frame it fades, gets the new marks
//  (PhosphorMarks.h) added, and is tone-mapped into a picture that Direct2D
//  draws into the window.
//

#pragma once

#include <GraphicsDevice.h>

#include "kathos/render/PhosphorMarks.h"

#include <kathos/scope/PhosphorBuffer.h>

#include <cstddef>
#include <cstdint>
#include <memory>

namespace kathos::ui {

class PhosphorGpu {
public:
    // Null when the shaders do not build.
    static std::unique_ptr<PhosphorGpu> create(GraphicsDevice& device);

    // A side x side image, cleared. No-op when the size is unchanged.
    void resize(int side);
    int side() const { return _side; }
    // Drop the image and break the trace.
    void clear();
    void setDotSize(float pixels) { _marks.setDotSize(pixels); }
    // One colour: the table from buildPhosphorLUT(). Bands: their colours
    // (0xAARRGGBB), mixed as renderPhosphorBands() mixes them.
    void setColours(const uint32_t lut[256], const uint32_t bandARGB[kPhosphorBands], bool bands, bool hotCore);

    // One frame: fade the image by `keep` and add the points; as
    // PhosphorMarks::lay(). Returns false once nothing is left to show.
    bool frame(const float* const* points, int layers, size_t count, float energy, float keep, bool connect, double dt,
               double persistence);

    bool lit() const { return _marks.lit(); }
    // The picture, premultiplied, for `context`; null when there is none.
    ID2D1Bitmap1* picture(ID2D1DeviceContext* context);

private:
    struct Image {
        ComPtr<ID3D11Texture2D> texture;
        ComPtr<ID3D11RenderTargetView> target;
        ComPtr<ID3D11ShaderResourceView> view;
    };
    PhosphorGpu() = default;
    bool makeShaders();
    Image makeImage(DXGI_FORMAT format) const;
    void setConstants(ID3D11Buffer* buffer, const void* data, size_t size) const;
    void addMarks(int layer, const std::vector<PhosphorMarks::Mark>& marks);
    void toneMap();

    ComPtr<ID3D11Device> _device;
    ComPtr<ID3D11DeviceContext> _context;
    ComPtr<ID3D11VertexShader> _fullscreen, _mark;
    ComPtr<ID3D11PixelShader> _decay, _light, _tone;
    ComPtr<ID3D11InputLayout> _markLayout;
    ComPtr<ID3D11BlendState> _add;
    ComPtr<ID3D11RasterizerState> _bothSides;
    ComPtr<ID3D11Buffer> _decayConstants, _depositConstants, _toneConstants, _markBuffer;
    size_t _markCapacity = 0;

    Image _glow[2];   // the afterglow, then the next frame's
    int _current = 0;
    Image _shown;     // tone-mapped
    ComPtr<ID2D1Bitmap1> _picture;
    ComPtr<ID2D1DeviceContext> _pictureContext;

    int _side = 0;
    bool _needsClear = true, _toneChanged = true;
    PhosphorMarks _marks;
};

} // namespace kathos::ui
