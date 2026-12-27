//
//  SpectrumGpu.mm
//  kathos-render
//

#include "SpectrumGpu.h"

#import "kathos/render/ThemeColor.h"

#import <Metal/Metal.h>

#include <algorithm>
#include <cmath>

namespace kathos::ui {

namespace {

// Curve samples per point: enough that a peak one point wide keeps its shape.
constexpr double kSamplesPerPoint = 4.0;

// The structs below are read by the shaders; keep them in step.
struct FrameParams {
    float width, height;      // the image, pixels
    float from, to;           // the plot along the frequency axis
    float base, top;          // the plot along the magnitude axis
    float firstColumn;
    uint32_t perPixel;
    uint32_t columns;
    uint32_t vertical;
    uint32_t pad[2];
};
static_assert(sizeof(FrameParams) == 48);

// Red, green, blue, alpha, not premultiplied, in the layer's colour space.
struct Rgba { float r = 0, g = 0, b = 0, a = 0; };

enum CurveKind : uint32_t { kArea = 0, kStripes = 1, kLine = 2 };

struct CurveParams {
    Rgba bottom, top;
    float gradientTop;        // magnitude (pixels) where `top` is reached
    float halfWidth;          // kLine, pixels
    uint32_t kind;
    uint32_t clipped;         // kStripes: only under the curve
};
static_assert(sizeof(CurveParams) == 48);

struct GpuRect {
    float x0, y0, x1, y1;     // pixels, y up
    Rgba bottom, top;
    float ledPitch, ledLit;   // 0: solid
    float pad[2];
};
static_assert(sizeof(GpuRect) == 64);

NSString* const kShaders = @R"(
#include <metal_stdlib>
using namespace metal;

struct Frame {
    float2 size;
    float from, to, base, top, firstColumn;
    uint perPixel, columns, vertical;
    uint2 pad;
};
struct Curve { float4 bottom, top; float gradientTop, halfWidth; uint kind, clipped; };
struct Rect { float4 r; float4 bottom, top; float ledPitch, ledLit; float2 pad; };

constant float kNoLineBelow = -1e8;

// Pixel (x right, y up) to clip space.
static float4 clipPosition(float2 p, float2 size) {
    return float4(p / size * 2.0 - 1.0, 0.0, 1.0);
}

static float4 premultiplied(float4 c, float coverage) {
    const float a = c.a * coverage;
    return float4(c.rgb * a, a);
}

// Curves: one quad per pixel along the frequency axis (u), as tall along the
// magnitude axis (v) as the shape is there. Quads never overlap, so neither
// do the parts of a see-through line.
struct CurveOut {
    float4 pos [[position]];
    uint column [[flat]];
};

// Pixels to each side whose line can reach into this one.
static int lineReach(float halfWidth) { return int(ceil(halfWidth + 1.0)); }

vertex CurveOut curveVertex(uint vid [[vertex_id]], uint iid [[instance_id]],
                            const device float* heights [[buffer(0)]],
                            constant Frame& f [[buffer(1)]], constant Curve& c [[buffer(2)]]) {
    const int per = int(f.perPixel), last = int(f.columns) * per;
    float lo = f.base, hi = f.base;
    if (c.kind == 1 && c.clipped == 0) {
        hi = f.top;
    } else if (c.kind != 2) {
        for (int i = 0; i <= per; ++i) hi = max(hi, heights[int(iid) * per + i]);
    } else {
        const int reach = lineReach(c.halfWidth);
        const int a = max(0, (int(iid) - reach) * per), b = min(last, (int(iid) + 1 + reach) * per);
        lo = 1e9;
        hi = -1e9;
        for (int i = a; i <= b; ++i) {
            const float h = heights[i];
            if (h < kNoLineBelow) continue;
            lo = min(lo, h);
            hi = max(hi, h);
        }
        lo -= c.halfWidth + 1.0;
        hi += c.halfWidth + 1.0;
    }
    CurveOut o;
    o.column = iid;
    const float u = f.firstColumn + float(iid) + float(vid & 1);
    float v = (vid & 2) ? ceil(hi) : floor(lo);
    if (!(hi > lo)) v = 0.0;   // nothing here: an empty quad
    o.pos = clipPosition(f.vertical != 0 ? float2(v, u) : float2(u, v), f.size);
    return o;
}

// Integral of clamp(t, 0, 1).
static float areaBelow(float t) { return t <= 0.0 ? 0.0 : (t < 1.0 ? 0.5 * t * t : t - 0.5); }

// How much of a pixel lies under an edge that goes from height a to b across
// it (both relative to the pixel's floor).
static float edgeCoverage(float a, float b) {
    if (abs(b - a) < 1e-2) return clamp(0.5 * (a + b), 0.0, 1.0);
    return (areaBelow(b) - areaBelow(a)) / (b - a);
}

static float segmentDistance(float2 p, float2 a, float2 b) {
    const float2 d = b - a;
    return length(p - a - d * clamp(dot(p - a, d) / max(dot(d, d), 1e-9), 0.0, 1.0));
}

fragment float4 curveFragment(CurveOut in [[stage_in]],
                              const device float* heights [[buffer(0)]],
                              constant Frame& f [[buffer(1)]], constant Curve& c [[buffer(2)]],
                              const device float* strengths [[buffer(3)]]) {
    const float2 at = float2(in.pos.x, f.size.y - in.pos.y);
    const float u = f.vertical != 0 ? at.y : at.x;
    const float v = f.vertical != 0 ? at.x : at.y;
    const int per = int(f.perPixel), column = int(in.column);
    // The part of this pixel inside the plot, along the frequency axis.
    float coverage = clamp(min(u + 0.5, f.to) - max(u - 0.5, f.from), 0.0, 1.0);

    if (c.kind == 2) {
        const int reach = lineReach(c.halfWidth);
        const int a = max(0, (column - reach) * per);
        const int b = min(int(f.columns), column + 1 + reach) * per;
        const float2 p = float2((u - f.firstColumn) * float(per), v);
        const float2 toPixels = float2(1.0 / float(per), 1.0);
        float d = 1e9;
        for (int i = a; i < b; ++i) {
            const float h0 = heights[i], h1 = heights[i + 1];
            if (h0 < kNoLineBelow || h1 < kNoLineBelow) continue;
            d = min(d, segmentDistance(p * toPixels, float2(float(i), h0) * toPixels,
                                       float2(float(i + 1), h1) * toPixels));
        }
        return premultiplied(c.bottom, coverage * clamp(c.halfWidth + 0.5 - d, 0.0, 1.0));
    }

    const float floorV = v - 0.5;
    if (c.kind == 0 || c.clipped != 0) {
        float under = 0.0;
        for (int i = 0; i < per; ++i) {
            const int s = column * per + i;
            under += edgeCoverage(max(heights[s], f.base) - floorV, max(heights[s + 1], f.base) - floorV);
        }
        coverage *= max(0.0, under / float(per) - clamp(f.base - floorV, 0.0, 1.0));
    } else {
        coverage *= clamp(min(floorV + 1.0, f.top) - max(floorV, f.base), 0.0, 1.0);
    }
    if (c.kind == 1) {
        float strength = 0.0;
        for (int i = 0; i < per; ++i) strength += strengths[column * per + i];
        return premultiplied(c.bottom, coverage * strength / float(per));
    }
    const float t = clamp((v - f.base) / max(c.gradientTop - f.base, 1e-3), 0.0, 1.0);
    return premultiplied(mix(c.bottom, c.top, t), coverage);
}

struct RectOut {
    float4 pos [[position]];
    uint index [[flat]];
};

vertex RectOut rectVertex(uint vid [[vertex_id]], uint iid [[instance_id]],
                          const device Rect* rects [[buffer(0)]], constant Frame& f [[buffer(1)]]) {
    const float4 r = rects[iid].r;
    RectOut o;
    o.index = iid;
    o.pos = clipPosition(float2((vid & 1) ? ceil(r.z) : floor(r.x), (vid & 2) ? ceil(r.w) : floor(r.y)), f.size);
    return o;
}

fragment float4 rectFragment(RectOut in [[stage_in]], const device Rect* rects [[buffer(0)]],
                             constant Frame& f [[buffer(1)]]) {
    const device Rect& q = rects[in.index];
    const float2 at = float2(in.pos.x, f.size.y - in.pos.y);
    const float2 covered = clamp(min(at + 0.5, q.r.zw) - max(at - 0.5, q.r.xy), 0.0, 1.0);
    float coverage = covered.x * covered.y;
    const float v = f.vertical != 0 ? at.x : at.y;
    if (q.ledPitch > 0.0 && fmod(v - f.base, q.ledPitch) >= q.ledLit) coverage = 0.0;
    const float2 ends = f.vertical != 0 ? q.r.xz : q.r.yw;
    const float t = clamp((v - ends.x) / max(ends.y - ends.x, 1e-3), 0.0, 1.0);
    return premultiplied(mix(q.bottom, q.top, t), coverage);
}
)";

constexpr MTLPixelFormat kLayerFormat = MTLPixelFormatBGRA8Unorm;

// One step of the frame, back to front.
struct Step {
    bool curve;
    CurveParams params{};     // curve
    size_t heights = 0;       // curve: offsets into the samples, in floats
    size_t strengths = 0;
    size_t first = 0;         // rectangles
    size_t count = 0;
};

} // namespace

struct SpectrumGpu::Objects {
    id<MTLDevice> device;
    id<MTLCommandQueue> queue;
    id<MTLRenderPipelineState> curve, rect;
    CAMetalLayer* layer;
    CGSize shownSize = CGSizeZero;   // of the last frame, pixels
    FrameParams frame{};
    double magnitude = 0.0;          // the plot along the magnitude axis, pixels
    float ledPitch = 0.0f, ledLit = 0.0f;
    std::vector<float> samples;      // every curve and strength row of the frame
    std::vector<GpuRect> rects;
    std::vector<Step> steps;
    NSColorSpace* space = [NSColorSpace displayP3ColorSpace];

    Rgba inLayer(const Colour& colour) const {
        NSColor* c = [nsColor(colour) colorUsingColorSpace:space];
        if (c == nil) return {};
        return {static_cast<float>(c.redComponent), static_cast<float>(c.greenComponent),
                static_cast<float>(c.blueComponent), static_cast<float>(c.alphaComponent)};
    }
};

std::unique_ptr<SpectrumGpu> SpectrumGpu::create() {
    id<MTLDevice> device = MTLCreateSystemDefaultDevice();
    if (device == nil) return nullptr;
    NSError* error = nil;
    id<MTLLibrary> library = [device newLibraryWithSource:kShaders options:nil error:&error];
    if (library == nil) {
        NSLog(@"Kathos Analyzer: GPU drawing unavailable: %@", error);
        return nullptr;
    }
    auto pipeline = [&](NSString* vertex, NSString* fragment) {
        MTLRenderPipelineDescriptor* d = [[MTLRenderPipelineDescriptor alloc] init];
        d.vertexFunction = [library newFunctionWithName:vertex];
        d.fragmentFunction = [library newFunctionWithName:fragment];
        // Premultiplied "over".
        MTLRenderPipelineColorAttachmentDescriptor* c = d.colorAttachments[0];
        c.pixelFormat = kLayerFormat;
        c.blendingEnabled = YES;
        c.sourceRGBBlendFactor = MTLBlendFactorOne;
        c.sourceAlphaBlendFactor = MTLBlendFactorOne;
        c.destinationRGBBlendFactor = MTLBlendFactorOneMinusSourceAlpha;
        c.destinationAlphaBlendFactor = MTLBlendFactorOneMinusSourceAlpha;
        NSError* e = nil;
        id<MTLRenderPipelineState> state = [device newRenderPipelineStateWithDescriptor:d error:&e];
        if (state == nil) NSLog(@"Kathos Analyzer: GPU drawing unavailable: %@", e);
        return state;
    };

    std::unique_ptr<SpectrumGpu> gpu(new SpectrumGpu());
    gpu->_o = std::make_unique<Objects>();
    Objects& o = *gpu->_o;
    o.device = device;
    o.queue = [device newCommandQueue];
    o.curve = pipeline(@"curveVertex", @"curveFragment");
    o.rect = pipeline(@"rectVertex", @"rectFragment");
    if (o.queue == nil || o.curve == nil || o.rect == nil) return nullptr;

    CAMetalLayer* layer = [CAMetalLayer layer];
    layer.device = device;
    layer.pixelFormat = kLayerFormat;
    layer.framebufferOnly = YES;
    layer.opaque = NO;
    layer.maximumDrawableCount = 3;
    o.layer = layer;
    return gpu;
}

SpectrumGpu::~SpectrumGpu() = default;

CALayer* SpectrumGpu::layer() const { return _o->layer; }

void SpectrumGpu::setColorSpace(NSColorSpace* space) {
    _o->space = space;
    _o->layer.colorspace = space.CGColorSpace;
}

void SpectrumGpu::begin(Size size, double scale, const Rect& plot, bool vertical) {
    Objects& o = *_o;
    _scale = scale > 0 ? scale : 1.0;
    _from = (vertical ? plot.y : plot.x) * _scale;
    _to = (vertical ? plot.maxY() : plot.maxX()) * _scale;
    const double base = (vertical ? plot.x : plot.y) * _scale;
    o.magnitude = (vertical ? plot.w : plot.h) * _scale;
    const double first = std::floor(_from);
    _columns = std::max(0, static_cast<int>(std::ceil(_to) - first));
    _perPixel = std::max(1, static_cast<int>(std::lround(kSamplesPerPoint / _scale)));

    FrameParams& f = o.frame;
    f.width = static_cast<float>(std::max(1.0, std::round(size.w * _scale)));
    f.height = static_cast<float>(std::max(1.0, std::round(size.h * _scale)));
    f.from = static_cast<float>(_from);
    f.to = static_cast<float>(_to);
    f.base = static_cast<float>(base);
    f.top = static_cast<float>(base + o.magnitude);
    f.firstColumn = static_cast<float>(first);
    f.perPixel = static_cast<uint32_t>(_perPixel);
    f.columns = static_cast<uint32_t>(_columns);
    f.vertical = vertical ? 1 : 0;

    o.ledPitch = o.ledLit = 0.0f;
    o.samples.clear();
    o.rects.clear();
    o.steps.clear();
}

double SpectrumGpu::sampleFraction(int i) const {
    const double at = std::floor(_from) + static_cast<double>(i) / _perPixel;
    return _to > _from ? (at - _from) / (_to - _from) : 0.0;
}

int SpectrumGpu::addCurve(const std::vector<float>& levels) {
    Objects& o = *_o;
    const size_t n = static_cast<size_t>(sampleCount());
    const int index = static_cast<int>(o.samples.size() / n);
    for (size_t i = 0; i < n; ++i) {
        const float level = i < levels.size() ? levels[i] : kNoLine;
        o.samples.push_back(level <= kNoLine ? kNoLine
                                             : o.frame.base + level * static_cast<float>(o.magnitude));
    }
    return index;
}

void SpectrumGpu::addArea(int curve, const Colour& bottom, const Colour& top, float topLevel) {
    Step s{.curve = true};
    s.params = {_o->inLayer(bottom), _o->inLayer(top), _o->frame.base + topLevel * static_cast<float>(_o->magnitude), 0.0f, kArea, 1};
    s.heights = s.strengths = static_cast<size_t>(curve) * static_cast<size_t>(sampleCount());
    _o->steps.push_back(s);
}

void SpectrumGpu::addStripes(const std::vector<float>& strengths, int under, const Colour& colour) {
    Objects& o = *_o;
    const Rgba c = o.inLayer(colour);
    const size_t n = static_cast<size_t>(sampleCount());
    Step s{.curve = true};
    s.params = {c, c, 0.0f, 0.0f, kStripes, under >= 0 ? 1u : 0u};
    s.strengths = o.samples.size();
    for (size_t i = 0; i < n; ++i) o.samples.push_back(i < strengths.size() ? strengths[i] : 0.0f);
    s.heights = under >= 0 ? static_cast<size_t>(under) * n : s.strengths;
    o.steps.push_back(s);
}

void SpectrumGpu::addLine(int curve, double width, const Colour& colour) {
    const Rgba c = _o->inLayer(colour);
    Step s{.curve = true};
    s.params = {c, c, 0.0f, static_cast<float>(width * _scale / 2.0), kLine, 0};
    s.heights = s.strengths = static_cast<size_t>(curve) * static_cast<size_t>(sampleCount());
    _o->steps.push_back(s);
}

void SpectrumGpu::setLedStripes(double pitch, double lit) {
    _o->ledPitch = static_cast<float>(pitch * _scale);
    _o->ledLit = static_cast<float>(lit * _scale);
}

void SpectrumGpu::addRects(const std::vector<Rect>& rects, const Colour& bottom, const Colour& top) {
    Objects& o = *_o;
    const Rgba from = o.inLayer(bottom), to = bottom == top ? from : o.inLayer(top);
    if (o.steps.empty() || o.steps.back().curve) o.steps.push_back(Step{.curve = false, .first = o.rects.size()});
    o.steps.back().count += rects.size();
    const auto pixels = [&](double points) { return static_cast<float>(points * _scale); };
    for (const Rect& r : rects) {
        o.rects.push_back({pixels(r.x), pixels(r.y), pixels(r.maxX()), pixels(r.maxY()), from, to, o.ledPitch, o.ledLit, {}});
    }
}

void SpectrumGpu::end() {
    Objects& o = *_o;
    const CGSize size = CGSizeMake(o.frame.width, o.frame.height);
    // After a resize the picture has to arrive together with the grid drawn
    // for the new size; otherwise it may come as soon as it is ready.
    const bool resized = !CGSizeEqualToSize(size, o.shownSize);
    if (resized) o.layer.drawableSize = size;
    o.layer.presentsWithTransaction = resized;
    id<CAMetalDrawable> drawable = [o.layer nextDrawable];
    if (drawable == nil) return;
    o.shownSize = size;

    MTLRenderPassDescriptor* pass = [MTLRenderPassDescriptor renderPassDescriptor];
    pass.colorAttachments[0].texture = drawable.texture;
    pass.colorAttachments[0].loadAction = MTLLoadActionClear;
    pass.colorAttachments[0].clearColor = MTLClearColorMake(0, 0, 0, 0);
    pass.colorAttachments[0].storeAction = MTLStoreActionStore;
    id<MTLCommandBuffer> commands = [o.queue commandBuffer];
    id<MTLRenderCommandEncoder> encoder = [commands renderCommandEncoderWithDescriptor:pass];
    [encoder setVertexBytes:&o.frame length:sizeof(o.frame) atIndex:1];
    [encoder setFragmentBytes:&o.frame length:sizeof(o.frame) atIndex:1];
    const auto upload = [&](const void* bytes, size_t length) -> id<MTLBuffer> {
        return length > 0 ? [o.device newBufferWithBytes:bytes length:length options:MTLResourceStorageModeShared] : nil;
    };
    id<MTLBuffer> samples = upload(o.samples.data(), o.samples.size() * sizeof(float));
    id<MTLBuffer> rects = upload(o.rects.data(), o.rects.size() * sizeof(GpuRect));
    for (const Step& s : o.steps) {
        if (s.curve) {
            if (samples == nil || _columns <= 0) continue;
            [encoder setRenderPipelineState:o.curve];
            [encoder setVertexBuffer:samples offset:s.heights * sizeof(float) atIndex:0];
            [encoder setVertexBytes:&s.params length:sizeof(s.params) atIndex:2];
            [encoder setFragmentBuffer:samples offset:s.heights * sizeof(float) atIndex:0];
            [encoder setFragmentBytes:&s.params length:sizeof(s.params) atIndex:2];
            [encoder setFragmentBuffer:samples offset:s.strengths * sizeof(float) atIndex:3];
            [encoder drawPrimitives:MTLPrimitiveTypeTriangleStrip vertexStart:0 vertexCount:4
                      instanceCount:static_cast<NSUInteger>(_columns)];
        } else {
            if (rects == nil) continue;
            [encoder setRenderPipelineState:o.rect];
            [encoder setVertexBuffer:rects offset:s.first * sizeof(GpuRect) atIndex:0];
            [encoder setFragmentBuffer:rects offset:s.first * sizeof(GpuRect) atIndex:0];
            [encoder drawPrimitives:MTLPrimitiveTypeTriangleStrip vertexStart:0 vertexCount:4 instanceCount:s.count];
        }
    }
    [encoder endEncoding];
    if (resized) {
        [commands commit];
        [commands waitUntilScheduled];
        [drawable present];
    } else {
        [commands presentDrawable:drawable];
        [commands commit];
    }
}

} // namespace kathos::ui
