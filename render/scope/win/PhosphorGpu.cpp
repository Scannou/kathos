//
//  PhosphorGpu.cpp
//  kathos-render
//

#include "PhosphorGpu.h"

#include <d3dcompiler.h>

#include <algorithm>
#include <cstring>
#include <iterator>

namespace kathos::ui {

namespace {

using Mark = PhosphorMarks::Mark;

struct DecayConstants {
    float keep, floorValue, cap, pad;
};

struct DepositConstants {
    float side, discRadius, discScale;
    uint32_t channel;
};

struct ToneConstants {
    uint32_t bands, hotCore, pad[2];
    float colour[kPhosphorBands][4];   // rgb, alpha
    uint32_t lut[256];
};

// Those of the Mac's PhosphorGpu, line for line.
constexpr char kShaders[] = R"(
struct Full { float4 pos : SV_Position; };

// One triangle covering the target.
Full fullscreen(uint vid : SV_VertexID) {
    const float2 p = float2((vid << 1) & 2, vid & 2);
    Full o;
    o.pos = float4(p * 2.0 - 1.0, 0.0, 1.0);
    return o;
}

Texture2D<float4> image : register(t0);

cbuffer Decay : register(b0) { float keep; float floorValue; float cap; float decayPad; };

float4 decay(Full i) : SV_Target {
    const float4 v = image.Load(int3(i.pos.xy, 0)) * keep;
    return min(v * step(floorValue, v), cap);
}

cbuffer Deposit : register(b1) { float side; float discRadius; float discScale; uint channel; };

struct MarkIn { float4 ab : MARK; float energy : ENERGY; uint kind : KIND; };
struct MarkOut {
    float4 pos : SV_Position;
    float2 local : LOCAL;
    nointerpolation float weight : WEIGHT;
    nointerpolation uint kind : KIND;
};

MarkOut mark(uint vid : SV_VertexID, MarkIn m) {
    const float2 corner = float2((vid & 1) ? 1.0 : -1.0, (vid & 2) ? 1.0 : -1.0);
    const float2 a = m.ab.xy, b = m.ab.zw;
    float2 at;
    MarkOut o;
    if (m.kind == 0) {
        // A strip along the segment, one pixel either side of it; the
        // energy spreads evenly along its length.
        const float2 d = b - a;
        const float len = sqrt(dot(d, d));
        const float2 along = len > 1e-4 ? d / max(len, 1e-4) : float2(1.0, 0.0);
        const float span = max(len, 1.0);
        const float2 across = float2(-along.y, along.x);
        at = (a + b) * 0.5 + along * (corner.x * span * 0.5) + across * corner.y;
        o.local = corner;
        o.weight = m.energy / span;
    } else if (m.kind == 1) {
        at = a + corner;
        o.local = corner;
        o.weight = m.energy;
    } else {
        const float reach = discRadius + 1.0;
        at = a + corner * reach;
        o.local = corner * reach;
        o.weight = m.energy * discScale;
    }
    o.kind = m.kind;
    // Pixel centres sit half a pixel in; y runs down the image, up in clip space.
    at += 0.5;
    o.pos = float4(at.x / side * 2.0 - 1.0, 1.0 - at.y / side * 2.0, 0.0, 1.0);
    return o;
}

float4 markLight(MarkOut i) : SV_Target {
    float w;
    if (i.kind == 0) {
        w = max(0.0, 1.0 - abs(i.local.y));
    } else if (i.kind == 1) {
        w = max(0.0, 1.0 - abs(i.local.x)) * max(0.0, 1.0 - abs(i.local.y));
    } else {
        w = saturate(discRadius + 0.5 - length(i.local));
    }
    return i.weight * w * float4(channel == 0, channel == 1, channel == 2, channel == 3);
}

cbuffer Tone : register(b2) {
    uint bands; uint hotCore; uint2 tonePad;
    float4 colours[3];
    uint4 lut[64];
};

// As PhosphorBuffer's toneIndex(): a soft shoulder into 256 steps.
uint toneIndex(float intensity) {
    return uint(min(intensity / (1.0 + intensity), 1.0) * 255.0 + 0.5);
}

float hotCoreAmount(float t) {
    const float h = max(t - 0.6, 0.0) / 0.4;
    return 0.75 * h * h;
}

float4 tone(Full i) : SV_Target {
    const float4 v = image.Load(int3(i.pos.xy, 0));
    if (bands == 0) {
        const uint index = toneIndex(v.r);
        const uint px = lut[index >> 2][index & 3];
        return float4(px & 0xFF, (px >> 8) & 0xFF, (px >> 16) & 0xFF, px >> 24) / 255.0;
    }
    // As renderPhosphorBands().
    float sum = 0.0, dark = 1.0, weight = 0.0;
    float3 colour = float3(0.0, 0.0, 0.0);
    [unroll] for (int b = 0; b < 3; ++b) {
        const float t = float(toneIndex(v[b])) / 255.0;
        const float w = t * colours[b].a;
        sum += t;
        dark *= 1.0 - t;
        weight += w;
        colour += colours[b].rgb * w;
    }
    if (!(weight > 0.0)) return float4(0.0, 0.0, 0.0, 0.0);
    const float t = 1.0 - dark;
    colour /= weight;
    const float hot = hotCore != 0 ? hotCoreAmount(t) : 0.0;
    const float alpha = t * weight / sum;
    return float4((colour + (1.0 - colour) * hot) * alpha, alpha);
}
)";

ComPtr<ID3DBlob> compile(const char* function, const char* model) {
    ComPtr<ID3DBlob> code, errors;
    const HRESULT made = D3DCompile(kShaders, sizeof kShaders - 1, nullptr, nullptr, nullptr, function, model,
                                    D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &code, &errors);
    if (FAILED(made)) {
        if (errors) OutputDebugStringA(static_cast<const char*>(errors->GetBufferPointer()));
        return nullptr;
    }
    return code;
}

ComPtr<ID3D11Buffer> constants(ID3D11Device* device, size_t size) {
    D3D11_BUFFER_DESC d{};
    d.ByteWidth = static_cast<UINT>(size);
    d.Usage = D3D11_USAGE_DYNAMIC;
    d.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    d.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    ComPtr<ID3D11Buffer> made;
    device->CreateBuffer(&d, nullptr, &made);
    return made;
}

} // namespace

std::unique_ptr<PhosphorGpu> PhosphorGpu::create(GraphicsDevice& device) {
    std::unique_ptr<PhosphorGpu> gpu(new PhosphorGpu);
    gpu->_device = device.d3d();
    gpu->_device->GetImmediateContext(&gpu->_context);
    return gpu->makeShaders() ? std::move(gpu) : nullptr;
}

bool PhosphorGpu::makeShaders() {
    const auto vertex = [&](const ComPtr<ID3DBlob>& code, ComPtr<ID3D11VertexShader>& out) {
        return code && SUCCEEDED(_device->CreateVertexShader(code->GetBufferPointer(), code->GetBufferSize(), nullptr, &out));
    };
    const auto pixel = [&](const char* function, ComPtr<ID3D11PixelShader>& out) {
        const ComPtr<ID3DBlob> code = compile(function, "ps_4_0");
        return code && SUCCEEDED(_device->CreatePixelShader(code->GetBufferPointer(), code->GetBufferSize(), nullptr, &out));
    };
    const ComPtr<ID3DBlob> mark = compile("mark", "vs_4_0");
    if (!vertex(compile("fullscreen", "vs_4_0"), _fullscreen) || !vertex(mark, _mark) || !pixel("decay", _decay) ||
        !pixel("markLight", _light) || !pixel("tone", _tone)) {
        return false;
    }
    // A Mark per instance, drawn as a strip of four corners.
    const D3D11_INPUT_ELEMENT_DESC layout[] = {
        {"MARK", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 0, D3D11_INPUT_PER_INSTANCE_DATA, 1},
        {"ENERGY", 0, DXGI_FORMAT_R32_FLOAT, 0, 16, D3D11_INPUT_PER_INSTANCE_DATA, 1},
        {"KIND", 0, DXGI_FORMAT_R32_UINT, 0, 20, D3D11_INPUT_PER_INSTANCE_DATA, 1},
    };
    D3D11_BLEND_DESC add{};
    add.RenderTarget[0].BlendEnable = TRUE;
    add.RenderTarget[0].SrcBlend = add.RenderTarget[0].DestBlend = D3D11_BLEND_ONE;
    add.RenderTarget[0].SrcBlendAlpha = add.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_ONE;
    add.RenderTarget[0].BlendOp = add.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
    add.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
    D3D11_RASTERIZER_DESC sides{};
    sides.FillMode = D3D11_FILL_SOLID;
    sides.CullMode = D3D11_CULL_NONE;
    sides.DepthClipEnable = TRUE;
    _decayConstants = constants(_device.Get(), sizeof(DecayConstants));
    _depositConstants = constants(_device.Get(), sizeof(DepositConstants));
    _toneConstants = constants(_device.Get(), sizeof(ToneConstants));
    return SUCCEEDED(_device->CreateInputLayout(layout, static_cast<UINT>(std::size(layout)), mark->GetBufferPointer(),
                                                mark->GetBufferSize(), &_markLayout)) &&
           SUCCEEDED(_device->CreateBlendState(&add, &_add)) && SUCCEEDED(_device->CreateRasterizerState(&sides, &_bothSides)) &&
           _decayConstants && _depositConstants && _toneConstants;
}

PhosphorGpu::Image PhosphorGpu::makeImage(DXGI_FORMAT format) const {
    D3D11_TEXTURE2D_DESC d{};
    d.Width = d.Height = static_cast<UINT>(_side);
    d.MipLevels = d.ArraySize = 1;
    d.Format = format;
    d.SampleDesc.Count = 1;
    d.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
    Image image;
    if (SUCCEEDED(_device->CreateTexture2D(&d, nullptr, &image.texture))) {
        _device->CreateRenderTargetView(image.texture.Get(), nullptr, &image.target);
        _device->CreateShaderResourceView(image.texture.Get(), nullptr, &image.view);
    }
    return image;
}

void PhosphorGpu::resize(int side) {
    side = std::max(side, 2);
    if (side == _side) return;
    _side = side;
    for (Image& glow : _glow) glow = makeImage(DXGI_FORMAT_R16G16B16A16_FLOAT);
    _picture.Reset();
    _shown = makeImage(DXGI_FORMAT_B8G8R8A8_UNORM);
    clear();
}

void PhosphorGpu::clear() {
    _needsClear = true;
    _marks.clear();
}

void PhosphorGpu::setConstants(ID3D11Buffer* buffer, const void* data, size_t size) const {
    D3D11_MAPPED_SUBRESOURCE mapped{};
    if (FAILED(_context->Map(buffer, 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) return;
    std::memcpy(mapped.pData, data, size);
    _context->Unmap(buffer, 0);
}

void PhosphorGpu::setColours(const uint32_t lut[256], const uint32_t bandARGB[kPhosphorBands], bool bands, bool hotCore) {
    ToneConstants t{};
    t.bands = bands ? 1 : 0;
    t.hotCore = hotCore ? 1 : 0;
    std::copy(lut, lut + 256, t.lut);
    for (int b = 0; b < kPhosphorBands; ++b) {
        const uint32_t c = bandARGB[b];
        for (int i = 0; i < 4; ++i) {
            const int shift = i == 3 ? 24 : 16 - 8 * i;
            t.colour[b][i] = static_cast<float>((c >> shift) & 0xFF) / 255.0f;
        }
    }
    setConstants(_toneConstants.Get(), &t, sizeof t);
    _toneChanged = true;
}

bool PhosphorGpu::frame(const float* const* points, int layers, size_t count, float energy, float keep, bool connect,
                        double dt, double persistence) {
    if (_side < 2 || !_glow[0].target || !_glow[1].target) return false;
    layers = std::clamp(layers, 1, kPhosphorBands);
    if (!_marks.lay(points, layers, count, energy, connect, _side, dt, persistence)) {
        if (!_marks.lit()) clear();
        return false;
    }

    // Fade into the other image, then add the new trace on top.
    const Image& from = _glow[_current];
    const Image& to = _glow[_current ^ 1];
    const D3D11_VIEWPORT all{0.0f, 0.0f, static_cast<float>(_side), static_cast<float>(_side), 0.0f, 1.0f};
    _context->ClearState();
    _context->RSSetViewports(1, &all);
    _context->RSSetState(_bothSides.Get());
    _context->OMSetRenderTargets(1, to.target.GetAddressOf(), nullptr);
    if (_needsClear) {
        const float black[4] = {};
        _context->ClearRenderTargetView(to.target.Get(), black);
        _needsClear = false;
    } else {
        const DecayConstants decay{std::clamp(keep, 0.0f, 1.0f), PhosphorMarks::kFloor, PhosphorMarks::kCap, 0.0f};
        setConstants(_decayConstants.Get(), &decay, sizeof decay);
        _context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        _context->VSSetShader(_fullscreen.Get(), nullptr, 0);
        _context->PSSetShader(_decay.Get(), nullptr, 0);
        _context->PSSetShaderResources(0, 1, from.view.GetAddressOf());
        _context->PSSetConstantBuffers(0, 1, _decayConstants.GetAddressOf());
        _context->Draw(3, 0);
    }
    _context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
    _context->IASetInputLayout(_markLayout.Get());
    _context->VSSetShader(_mark.Get(), nullptr, 0);
    _context->PSSetShader(_light.Get(), nullptr, 0);
    _context->OMSetBlendState(_add.Get(), nullptr, 0xFFFFFFFF);
    for (int l = 0; l < layers; ++l) addMarks(l, _marks.marks(l));
    _context->ClearState();
    _current ^= 1;
    _toneChanged = true;
    return true;
}

void PhosphorGpu::addMarks(int layer, const std::vector<Mark>& marks) {
    if (marks.empty()) return;
    if (marks.size() > _markCapacity) {
        _markBuffer.Reset();
        _markCapacity = marks.size() + marks.size() / 2;
        D3D11_BUFFER_DESC d{};
        d.ByteWidth = static_cast<UINT>(_markCapacity * sizeof(Mark));
        d.Usage = D3D11_USAGE_DYNAMIC;
        d.BindFlags = D3D11_BIND_VERTEX_BUFFER;
        d.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        if (FAILED(_device->CreateBuffer(&d, nullptr, &_markBuffer))) {
            _markCapacity = 0;
            return;
        }
    }
    setConstants(_markBuffer.Get(), marks.data(), marks.size() * sizeof(Mark));
    const DepositConstants deposit{static_cast<float>(_side), _marks.discRadius(), _marks.discScale(), static_cast<uint32_t>(layer)};
    setConstants(_depositConstants.Get(), &deposit, sizeof deposit);
    const UINT stride = sizeof(Mark), offset = 0;
    _context->IASetVertexBuffers(0, 1, _markBuffer.GetAddressOf(), &stride, &offset);
    _context->VSSetConstantBuffers(1, 1, _depositConstants.GetAddressOf());
    _context->PSSetConstantBuffers(1, 1, _depositConstants.GetAddressOf());
    _context->DrawInstanced(4, static_cast<UINT>(marks.size()), 0, 0);
}

void PhosphorGpu::toneMap() {
    const D3D11_VIEWPORT all{0.0f, 0.0f, static_cast<float>(_side), static_cast<float>(_side), 0.0f, 1.0f};
    _context->ClearState();
    _context->RSSetViewports(1, &all);
    _context->RSSetState(_bothSides.Get());
    _context->OMSetRenderTargets(1, _shown.target.GetAddressOf(), nullptr);
    _context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    _context->VSSetShader(_fullscreen.Get(), nullptr, 0);
    _context->PSSetShader(_tone.Get(), nullptr, 0);
    _context->PSSetShaderResources(0, 1, _glow[_current].view.GetAddressOf());
    _context->PSSetConstantBuffers(2, 1, _toneConstants.GetAddressOf());
    _context->Draw(3, 0);
    _context->ClearState();
    _toneChanged = false;
}

ID2D1Bitmap1* PhosphorGpu::picture(ID2D1DeviceContext* context) {
    if (!_marks.lit() || !_shown.target) return nullptr;
    if (_toneChanged) toneMap();
    if (!_picture || _pictureContext.Get() != context) {
        ComPtr<IDXGISurface> surface;
        D2D1_BITMAP_PROPERTIES1 properties{};
        properties.pixelFormat = {DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED};
        properties.dpiX = properties.dpiY = 96.0f;
        _picture.Reset();
        if (FAILED(_shown.texture.As(&surface)) ||
            FAILED(context->CreateBitmapFromDxgiSurface(surface.Get(), &properties, &_picture))) {
            return nullptr;
        }
        _pictureContext = context;
    }
    return _picture.Get();
}

} // namespace kathos::ui
