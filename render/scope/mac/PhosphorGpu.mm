//
//  PhosphorGpu.mm
//  kathos-render
//

#include "PhosphorGpu.h"

#import <Metal/Metal.h>

#include <algorithm>
#include <vector>

namespace kathos::ui {

namespace {

using Mark = PhosphorMarks::Mark;

struct DepositParams {
    float side;
    float discRadius;
    float discScale;
    uint32_t channel;
};

struct ToneParams {
    uint32_t bands;
    uint32_t hotCore;
    uint32_t pad[2];
    float colour[kPhosphorBands][4];   // rgb, alpha
};

NSString* const kShaders = @R"(
#include <metal_stdlib>
using namespace metal;

struct Full { float4 pos [[position]]; };

// One triangle covering the target.
vertex Full fullscreen(uint vid [[vertex_id]]) {
    const float2 p = float2((vid << 1) & 2, vid & 2);
    Full o;
    o.pos = float4(p * 2.0 - 1.0, 0.0, 1.0);
    return o;
}

struct DecayParams { float keep; float floorValue; float cap; };

fragment float4 decay(Full in [[stage_in]], texture2d<float, access::read> image [[texture(0)]],
                      constant DecayParams& p [[buffer(0)]]) {
    float4 v = image.read(uint2(in.pos.xy)) * p.keep;
    v = select(v, float4(0.0), v < p.floorValue);
    return min(v, float4(p.cap));
}

struct Mark { float2 a; float2 b; float energy; uint kind; };
struct DepositParams { float side; float discRadius; float discScale; uint channel; };

struct MarkOut {
    float4 pos [[position]];
    float2 local;
    float weight [[flat]];
    uint kind [[flat]];
};

vertex MarkOut mark(uint vid [[vertex_id]], uint iid [[instance_id]],
                    const device Mark* marks [[buffer(0)]], constant DepositParams& p [[buffer(1)]]) {
    const Mark m = marks[iid];
    const float2 corner = float2((vid & 1) ? 1.0 : -1.0, (vid & 2) ? 1.0 : -1.0);
    float2 at;
    MarkOut o;
    if (m.kind == 0) {
        // A strip along the segment, one pixel either side of it; the
        // energy spreads evenly along its length.
        const float2 d = m.b - m.a;
        const float length = sqrt(dot(d, d));
        const float2 along = length > 1e-4 ? d / length : float2(1.0, 0.0);
        const float span = max(length, 1.0);
        const float2 across = float2(-along.y, along.x);
        at = (m.a + m.b) * 0.5 + along * (corner.x * span * 0.5) + across * corner.y;
        o.local = corner;
        o.weight = m.energy / span;
    } else if (m.kind == 1) {
        at = m.a + corner;
        o.local = corner;
        o.weight = m.energy;
    } else {
        const float reach = p.discRadius + 1.0;
        at = m.a + corner * reach;
        o.local = corner * reach;
        o.weight = m.energy * p.discScale;
    }
    o.kind = m.kind;
    // Pixel centres sit half a pixel in; y runs down the image, up in clip space.
    at += 0.5;
    o.pos = float4(at.x / p.side * 2.0 - 1.0, 1.0 - at.y / p.side * 2.0, 0.0, 1.0);
    return o;
}

fragment float4 markLight(MarkOut in [[stage_in]], constant DepositParams& p [[buffer(0)]]) {
    float w;
    if (in.kind == 0) {
        w = max(0.0, 1.0 - abs(in.local.y));
    } else if (in.kind == 1) {
        w = max(0.0, 1.0 - abs(in.local.x)) * max(0.0, 1.0 - abs(in.local.y));
    } else {
        w = clamp(p.discRadius + 0.5 - length(in.local), 0.0, 1.0);
    }
    float4 out = float4(0.0);
    out[p.channel] = in.weight * w;
    return out;
}

// As PhosphorBuffer's toneIndex(): a soft shoulder into 256 steps.
static uint toneIndex(float intensity) {
    float v = intensity / (1.0 + intensity);
    if (!(v < 1.0)) v = 1.0;
    return uint(v * 255.0 + 0.5);
}

static float hotCoreAmount(float t) {
    if (t <= 0.6) return 0.0;
    const float h = (t - 0.6) / 0.4;
    return 0.75 * h * h;
}

struct ToneParams { uint bands; uint hotCore; uint2 pad; float4 colour[3]; };

fragment float4 tone(Full in [[stage_in]], texture2d<float, access::read> image [[texture(0)]],
                     constant uint* lut [[buffer(0)]], constant ToneParams& p [[buffer(1)]]) {
    const float4 v = image.read(uint2(in.pos.xy));
    if (p.bands == 0) {
        const uint px = lut[toneIndex(v.r)];
        return float4(uint4(px & 0xFF, (px >> 8) & 0xFF, (px >> 16) & 0xFF, px >> 24)) / 255.0;
    }
    // As renderPhosphorBands().
    float sum = 0.0, dark = 1.0, weight = 0.0;
    float3 colour = float3(0.0);
    for (int b = 0; b < 3; ++b) {
        const uint index = toneIndex(v[b]);
        if (index == 0) continue;
        const float t = float(index) / 255.0;
        const float w = t * p.colour[b].a;
        sum += t;
        dark *= 1.0 - t;
        weight += w;
        colour += p.colour[b].rgb * w;
    }
    if (!(weight > 0.0)) return float4(0.0);
    const float t = 1.0 - dark;
    colour /= weight;
    const float hot = p.hotCore != 0 ? hotCoreAmount(t) : 0.0;
    const float alpha = t * weight / sum;
    return float4((colour + (1.0 - colour) * hot) * alpha, alpha);
}
)";

constexpr MTLPixelFormat kImageFormat = MTLPixelFormatRGBA16Float;
constexpr MTLPixelFormat kLayerFormat = MTLPixelFormatBGRA8Unorm;

} // namespace

struct PhosphorGpu::Objects {
    id<MTLDevice> device;
    id<MTLCommandQueue> queue;
    id<MTLRenderPipelineState> decay, mark, tone;
    CAMetalLayer* layer;
    id<MTLTexture> image[2];   // the afterglow, then the next frame's
    int current = 0;
    uint32_t lut[256] = {};
    ToneParams toneParams{};
};

std::unique_ptr<PhosphorGpu> PhosphorGpu::create() {
    id<MTLDevice> device = MTLCreateSystemDefaultDevice();
    if (device == nil) return nullptr;
    NSError* error = nil;
    id<MTLLibrary> library = [device newLibraryWithSource:kShaders options:nil error:&error];
    if (library == nil) {
        NSLog(@"Kathos Vectorscope: GPU trace unavailable: %@", error);
        return nullptr;
    }

    auto pipeline = [&](NSString* vertex, NSString* fragment, MTLPixelFormat format, bool additive) {
        MTLRenderPipelineDescriptor* d = [[MTLRenderPipelineDescriptor alloc] init];
        d.vertexFunction = [library newFunctionWithName:vertex];
        d.fragmentFunction = [library newFunctionWithName:fragment];
        d.colorAttachments[0].pixelFormat = format;
        if (additive) {
            d.colorAttachments[0].blendingEnabled = YES;
            d.colorAttachments[0].rgbBlendOperation = MTLBlendOperationAdd;
            d.colorAttachments[0].alphaBlendOperation = MTLBlendOperationAdd;
            d.colorAttachments[0].sourceRGBBlendFactor = MTLBlendFactorOne;
            d.colorAttachments[0].sourceAlphaBlendFactor = MTLBlendFactorOne;
            d.colorAttachments[0].destinationRGBBlendFactor = MTLBlendFactorOne;
            d.colorAttachments[0].destinationAlphaBlendFactor = MTLBlendFactorOne;
        }
        NSError* e = nil;
        id<MTLRenderPipelineState> state = [device newRenderPipelineStateWithDescriptor:d error:&e];
        if (state == nil) NSLog(@"Kathos Vectorscope: GPU trace unavailable: %@", e);
        return state;
    };

    std::unique_ptr<PhosphorGpu> gpu(new PhosphorGpu());
    gpu->_o = std::make_unique<Objects>();
    Objects& o = *gpu->_o;
    o.device = device;
    o.queue = [device newCommandQueue];
    o.decay = pipeline(@"fullscreen", @"decay", kImageFormat, false);
    o.mark = pipeline(@"mark", @"markLight", kImageFormat, true);
    o.tone = pipeline(@"fullscreen", @"tone", kLayerFormat, false);
    if (o.queue == nil || o.decay == nil || o.mark == nil || o.tone == nil) return nullptr;

    CAMetalLayer* layer = [CAMetalLayer layer];
    layer.device = device;
    layer.pixelFormat = kLayerFormat;
    layer.framebufferOnly = YES;
    layer.opaque = NO;
    layer.hidden = YES;
    layer.maximumDrawableCount = 3;
    o.layer = layer;
    return gpu;
}

PhosphorGpu::~PhosphorGpu() = default;

CALayer* PhosphorGpu::layer() const { return _o->layer; }

void PhosphorGpu::resize(int side) {
    side = std::max(side, 2);
    if (side == _side) return;
    _side = side;
    MTLTextureDescriptor* d = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:kImageFormat
                                                                                width:side
                                                                               height:side
                                                                            mipmapped:NO];
    d.usage = MTLTextureUsageRenderTarget | MTLTextureUsageShaderRead;
    d.storageMode = MTLStorageModePrivate;
    for (auto& image : _o->image) image = [_o->device newTextureWithDescriptor:d];
    _o->layer.drawableSize = CGSizeMake(side, side);
    clear();
}

void PhosphorGpu::clear() {
    _needsClear = true;
    _marks.clear();
    _o->layer.hidden = YES;
}

void PhosphorGpu::setColorSpace(CGColorSpaceRef space) {
    _o->layer.colorspace = space;
}

void PhosphorGpu::setColours(const uint32_t lut[256], const uint32_t bandARGB[kPhosphorBands], bool bands,
                             bool hotCore) {
    std::copy(lut, lut + 256, _o->lut);
    ToneParams& t = _o->toneParams;
    t.bands = bands ? 1 : 0;
    t.hotCore = hotCore ? 1 : 0;
    for (int b = 0; b < kPhosphorBands; ++b) {
        const uint32_t c = bandARGB[b];
        t.colour[b][0] = static_cast<float>((c >> 16) & 0xFF) / 255.0f;
        t.colour[b][1] = static_cast<float>((c >> 8) & 0xFF) / 255.0f;
        t.colour[b][2] = static_cast<float>(c & 0xFF) / 255.0f;
        t.colour[b][3] = static_cast<float>((c >> 24) & 0xFF) / 255.0f;
    }
}

bool PhosphorGpu::frame(const float* const* points, int layers, size_t count, float energy, float keep,
                        bool connect, double dt, double persistence) {
    if (_side < 2) return false;
    layers = std::clamp(layers, 1, kPhosphorBands);
    if (!_marks.lay(points, layers, count, energy, connect, _side, dt, persistence)) {
        if (!_marks.lit()) clear();
        return false;
    }

    Objects& o = *_o;
    id<MTLCommandBuffer> commands = [o.queue commandBuffer];
    id<MTLTexture> from = o.image[o.current];
    id<MTLTexture> to = o.image[o.current ^ 1];

    // Fade into the other image, then add the new trace on top.
    MTLRenderPassDescriptor* pass = [MTLRenderPassDescriptor renderPassDescriptor];
    pass.colorAttachments[0].texture = to;
    pass.colorAttachments[0].loadAction = _needsClear ? MTLLoadActionClear : MTLLoadActionDontCare;
    pass.colorAttachments[0].clearColor = MTLClearColorMake(0, 0, 0, 0);
    pass.colorAttachments[0].storeAction = MTLStoreActionStore;
    id<MTLRenderCommandEncoder> encoder = [commands renderCommandEncoderWithDescriptor:pass];
    if (!_needsClear) {
        const float decayParams[3] = {std::clamp(keep, 0.0f, 1.0f), PhosphorMarks::kFloor, PhosphorMarks::kCap};
        [encoder setRenderPipelineState:o.decay];
        [encoder setFragmentTexture:from atIndex:0];
        [encoder setFragmentBytes:decayParams length:sizeof(decayParams) atIndex:0];
        [encoder drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];
    }
    _needsClear = false;
    [encoder setRenderPipelineState:o.mark];
    for (int l = 0; l < layers; ++l) {
        const std::vector<Mark>& marks = _marks.marks(l);
        if (marks.empty()) continue;
        const DepositParams params{static_cast<float>(_side), _marks.discRadius(), _marks.discScale(), static_cast<uint32_t>(l)};
        id<MTLBuffer> buffer = [o.device newBufferWithBytes:marks.data()
                                                     length:marks.size() * sizeof(Mark)
                                                    options:MTLResourceStorageModeShared];
        [encoder setVertexBuffer:buffer offset:0 atIndex:0];
        [encoder setVertexBytes:&params length:sizeof(params) atIndex:1];
        [encoder setFragmentBytes:&params length:sizeof(params) atIndex:0];
        [encoder drawPrimitives:MTLPrimitiveTypeTriangleStrip
                    vertexStart:0
                    vertexCount:4
                  instanceCount:marks.size()];
    }
    [encoder endEncoding];
    o.current ^= 1;

    // Tone-map into the layer.
    if (id<CAMetalDrawable> drawable = [o.layer nextDrawable]) {
        MTLRenderPassDescriptor* show = [MTLRenderPassDescriptor renderPassDescriptor];
        show.colorAttachments[0].texture = drawable.texture;
        show.colorAttachments[0].loadAction = MTLLoadActionDontCare;
        show.colorAttachments[0].storeAction = MTLStoreActionStore;
        id<MTLRenderCommandEncoder> toneEncoder = [commands renderCommandEncoderWithDescriptor:show];
        [toneEncoder setRenderPipelineState:o.tone];
        [toneEncoder setFragmentTexture:to atIndex:0];
        [toneEncoder setFragmentBytes:o.lut length:sizeof(o.lut) atIndex:0];
        [toneEncoder setFragmentBytes:&o.toneParams length:sizeof(o.toneParams) atIndex:1];
        [toneEncoder drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];
        [toneEncoder endEncoding];
        [commands presentDrawable:drawable];
    }
    [commands commit];

    o.layer.hidden = NO;
    return true;
}

} // namespace kathos::ui
