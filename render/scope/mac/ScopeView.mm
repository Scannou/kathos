//
//  ScopeView.mm
//  kathos-render (ported from foo_jl_vectorscope_mac VectorscopeView.mm)
//

#include "kathos/render/ScopeView.h"

#import "kathos/render/AnimatedView.h"
#import "kathos/render/ThemeColor.h"

#include "kathos/render/ScopePicture.h"

#include "PhosphorGpu.h"

#import <QuartzCore/QuartzCore.h>

#include <kathos/scope/PhosphorBuffer.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <memory>
#include <vector>

using namespace kathos;
using namespace kathos::scope;

namespace {
    // Trace image resolution: device pixels, in steps so a live resize does
    // not reallocate (and clear) the afterglow on every mouse move.
    const NSInteger kTraceStep = 16;
    const NSInteger kTraceMinSide = 32;
    const NSInteger kTraceMaxSide = 1024;

    // The background, grid and labels stay in the layer's backing store. A
    // GPU error can drop that store (the plot turned plain grey until a
    // resize), so the view is redrawn this often anyway.
    const double kFullRedrawInterval = 1.0;
}

// The grid and correlation bars drawn through the canvas, the afterglow trace
// on top in a layer of its own, drawn with Metal (PhosphorGpu) or, without it,
// as an image the CPU builds.
@interface KathosScopeView : KathosAnimatedView
- (void)applySettings:(const ScopeSettings &)settings;
- (void)advanceTrace:(const float *)xy
               bands:(const float * const *)bands
               count:(NSInteger)count
          sampleRate:(double)sampleRate
           deltaTime:(double)dt;
- (void)setCorrelation:(float)wide
                silent:(bool)wideSilent
                 bands:(const float *)bands
           bandsSilent:(const bool *)bandsSilent;
@end

// The moving part of the correlation meter: the bars and their readouts, in
// a view just large enough for them. Redrawn every frame, they would
// otherwise have the scope view's whole backing store updated with them.
@interface KathosScopeBarsView : NSView
@property (nonatomic, copy, nullable) void (^drawHandler)(void);
@end

@implementation KathosScopeBarsView
- (BOOL)isOpaque { return NO; }
- (NSView *)hitTest:(NSPoint)point { return nil; }   // the mouse is the scope view's
- (void)drawRect:(NSRect)dirtyRect {
    if (self.drawHandler) self.drawHandler();
}
@end

@implementation KathosScopeView {
    // The afterglow on the GPU; without one (or with KATHOS_SCOPE_CPU set, as
    // the snapshot tool does: it cannot capture a Metal layer) in
    // _phosphor: one buffer, or one per band when the trace is coloured by
    // band.
    std::unique_ptr<kathos::ui::PhosphorGpu> _gpu;
    PhosphorBuffer _phosphor[kPhosphorBands];
    int      _traceSide;     // the afterglow image's side in pixels
    uint32_t _lut[256];      // in _imageColorSpace
    uint32_t _bandMatched[kPhosphorBands];  // band colours in _imageColorSpace
    bool     _lutDirty;
    bool     _traceEmpty;
    CALayer *_traceLayer;
    CGColorSpaceRef _colorSpace;       // theme colours': Display P3
    CGColorSpaceRef _imageColorSpace;  // the window's, or _colorSpace without a window

    ScopeSettings _settings;
    double   _persistence;   // seconds
    float    _brightness;    // energy multiplier

    // Layout (recomputed on resize / settings change)
    scope_layout::Result _layout;
    NSRect   _plotRect;      // square the diamond is inscribed in; empty = hidden
    KathosScopeBarsView *_barsView;   // over the correlation meter
    CorrelationBars _bars;
    kathos::ui::Colour _negativeColor;   // of readings below zero: the system's red
    double   _sinceFullRedraw; // seconds
}

- (instancetype)initWithFrame:(NSRect)frameRect {
    self = [super initWithFrame:frameRect];
    if (self) {
        self.wantsLayer = YES;
        // The afterglow image is built from theme colours: Display P3.
        _colorSpace = kathos::ui::createThemeColorSpace();
        _imageColorSpace = CGColorSpaceRetain(_colorSpace);
        _traceEmpty = true;
        [self updateNegativeColor];

        if (!std::getenv("KATHOS_SCOPE_CPU")) _gpu = kathos::ui::PhosphorGpu::create();
        if (_gpu) _gpu->setColorSpace(_imageColorSpace);
        _traceLayer = _gpu ? _gpu->layer() : [CALayer layer];
        _traceLayer.contentsGravity = kCAGravityResize;
        _traceLayer.magnificationFilter = kCAFilterLinear;
        _traceLayer.minificationFilter = kCAFilterLinear;
        // The image changes every frame; implicit cross-fades would smear it.
        _traceLayer.actions = @{ @"contents": [NSNull null], @"bounds": [NSNull null],
                                 @"position": [NSNull null], @"hidden": [NSNull null] };
        [self.layer addSublayer:_traceLayer];

        _barsView = [[KathosScopeBarsView alloc] initWithFrame:NSZeroRect];
        _barsView.wantsLayer = YES;
        __weak KathosScopeView *weakSelf = self;
        _barsView.drawHandler = ^{ [weakSelf drawBars]; };
        [self addSubview:_barsView];

        [self applySettings:ScopeSettings{}];
    }
    return self;
}

- (void)dealloc {
    if (_colorSpace) CGColorSpaceRelease(_colorSpace);
    if (_imageColorSpace) CGColorSpaceRelease(_imageColorSpace);
}

- (BOOL)isFlipped { return NO; }  // origin bottom-left: y grows upward like the scope

- (void)applySettings:(const ScopeSettings &)settings {
    const int layers = [self layerCount];
    _settings = settings.sanitized();
    if ([self layerCount] != layers) {
        // The layers mean something else now; drop them (and their memory).
        for (PhosphorBuffer &layer : _phosphor) layer = PhosphorBuffer();
        _traceEmpty = true;
        if (_gpu) _gpu->clear();
        else _traceLayer.contents = nil;
    }
    _persistence  = _settings.persistenceMs / 1000.0;
    // 0-100 slider -> 0.1x .. 4x, exponential so each step looks even.
    _brightness   = 0.1f * std::pow(40.0f, static_cast<float>(_settings.brightness) / 100.0f);
    _bars.configure(_settings);
    _lutDirty = true;
    [self updateLayout];
    [self setNeedsDisplay:YES];
}

#pragma mark - Layout

- (bool)bandTrace { return _settings.traceColorMode == TraceColorBands; }

- (int)layerCount { return [self bandTrace] ? kPhosphorBands : 1; }

- (void)updateLayout {
    _layout = layoutFor({self.bounds.size.width, self.bounds.size.height}, _settings);
    _plotRect = NSMakeRect(_layout.plot.x, _layout.plot.y, _layout.plot.w, _layout.plot.h);
    // The view covers the strip; its coordinates stay the scope view's.
    const NSRect strip = NSMakeRect(_layout.meter.x, _layout.meter.y, _layout.meter.w, _layout.meter.h);
    _barsView.hidden = _layout.meter.empty();
    _barsView.frame = strip;
    _barsView.boundsOrigin = strip.origin;
    [_barsView setNeedsDisplay:YES];

    [CATransaction begin];
    [CATransaction setDisableActions:YES];
    _traceLayer.hidden = NSIsEmptyRect(_plotRect);
    _traceLayer.frame = _plotRect;
    [CATransaction commit];

    if (!NSIsEmptyRect(_plotRect)) {
        const CGFloat scale = self.window ? self.window.backingScaleFactor : 2.0;
        NSInteger px = (NSInteger)std::lround(_plotRect.size.width * scale / kTraceStep) * kTraceStep;
        px = std::max(kTraceMinSide, std::min(px, kTraceMaxSide));
        if (_gpu) {
            if (px != _gpu->side()) {
                _gpu->resize((int)px);
                _traceEmpty = true;
            }
        } else if (px != _phosphor[0].side()) {
            for (int i = 0; i < [self layerCount]; ++i) _phosphor[i].resize((int)px);
            _traceEmpty = true;
            _traceLayer.contents = nil;
        }
        _traceSide = (int)px;
        // Dot size is set in points; the image works in its own pixels.
        const double pixelsPerPoint = _traceSide / _plotRect.size.width;
        const float dot = (float)(scope_layout::dotSize(_settings.dotSizeTenths / 10.0, _plotRect.size.width) * pixelsPerPoint);
        if (_gpu) _gpu->setDotSize(dot);
        else for (int i = 0; i < [self layerCount]; ++i) _phosphor[i].setDotSize(dot);
    }
}

- (void)setFrameSize:(NSSize)newSize {
    [super setFrameSize:newSize];
    [self updateLayout];
    [self setNeedsDisplay:YES];
}

// The trace resolution follows the screen's pixel density, its colours the
// screen's colour space.
- (void)viewDidChangeBackingProperties {
    [super viewDidChangeBackingProperties];
    [self updateImageColorSpace];
    [self updateLayout];
}

- (void)viewDidMoveToWindow {
    [super viewDidMoveToWindow];
    [self updateImageColorSpace];
    [self updateLayout];
}

// The trace image is built in the window's colour space. An image in any
// other space is colour-converted by Core Animation, on the main thread,
// every frame.
- (void)updateImageColorSpace {
    CGColorSpaceRef target = self.window.colorSpace.CGColorSpace;
    if (!target) target = _colorSpace;
    if (_imageColorSpace && CFEqual(target, _imageColorSpace)) return;
    if (_imageColorSpace) CGColorSpaceRelease(_imageColorSpace);
    _imageColorSpace = CGColorSpaceRetain(target);
    if (_gpu) _gpu->setColorSpace(_imageColorSpace);
    _lutDirty = true;
}

// Convert `n` premultiplied RGBA pixels from the theme colour space to the
// image's, in place, the way Core Animation would have converted the image.
- (void)matchPixels:(uint32_t *)px count:(size_t)n {
    if (!_imageColorSpace || CFEqual(_imageColorSpace, _colorSpace)) return;
    const CGBitmapInfo info = (CGBitmapInfo)kCGImageAlphaPremultipliedLast;
    std::vector<uint32_t> out(n, 0);
    CGContextRef ctx = CGBitmapContextCreate(out.data(), n, 1, 8, n * 4, _imageColorSpace, info);
    CGDataProviderRef provider = CGDataProviderCreateWithData(NULL, px, n * 4, NULL);
    CGImageRef image = provider ? CGImageCreate(n, 1, 8, 32, n * 4, _colorSpace, info,
                                                provider, NULL, false, kCGRenderingIntentDefault) : NULL;
    if (ctx && image) {
        CGContextSetBlendMode(ctx, kCGBlendModeCopy);
        CGContextSetInterpolationQuality(ctx, kCGInterpolationNone);
        CGContextDrawImage(ctx, CGRectMake(0, 0, n, 1), image);
        std::copy(out.begin(), out.end(), px);
    }
    if (image) CGImageRelease(image);
    if (provider) CGDataProviderRelease(provider);
    if (ctx) CGContextRelease(ctx);
}

// Band colours (ARGB, not premultiplied) in the image's colour space. Bands
// mix per pixel, so their colours are matched rather than the result.
- (void)matchBandColours:(const uint32_t *)argb {
    uint32_t px[kPhosphorBands];
    uint8_t *rgba = reinterpret_cast<uint8_t *>(px);
    for (int b = 0; b < kPhosphorBands; ++b) {
        rgba[b * 4 + 0] = (argb[b] >> 16) & 0xFF;
        rgba[b * 4 + 1] = (argb[b] >> 8) & 0xFF;
        rgba[b * 4 + 2] = argb[b] & 0xFF;
        rgba[b * 4 + 3] = 0xFF;
    }
    [self matchPixels:px count:kPhosphorBands];
    for (int b = 0; b < kPhosphorBands; ++b) {
        _bandMatched[b] = (argb[b] & 0xFF000000u) | ((uint32_t)rgba[b * 4 + 0] << 16) |
                          ((uint32_t)rgba[b * 4 + 1] << 8) | rgba[b * 4 + 2];
    }
}

// The theme's colours for the view's appearance: Display P3 (ThemeColor.h).
- (const ScopeColors &)colors {
    return [self isDarkAppearance] ? _settings.dark : _settings.light;
}

#pragma mark - Trace

- (void)advanceTrace:(const float *)xy
               bands:(const float * const *)bands
               count:(NSInteger)count
          sampleRate:(double)sampleRate
           deltaTime:(double)dt {
    _sinceFullRedraw += dt;
    if (_sinceFullRedraw >= kFullRedrawInterval) {
        _sinceFullRedraw = 0.0;
        [self setNeedsDisplay:YES];
        [_barsView setNeedsDisplay:YES];
    }
    if (_bars.advance(dt) && !_layout.meter.empty()) [_barsView setNeedsDisplay:YES];

    if (NSIsEmptyRect(_plotRect) || _traceSide < kTraceMinSide) return;
    const int layers = [self layerCount];
    const float *points[kPhosphorBands] = { xy, NULL, NULL };
    if ([self bandTrace]) {
        for (int i = 0; i < layers; ++i) points[i] = bands ? bands[i] : NULL;
    }
    for (int i = 0; i < layers; ++i) if (!points[i]) count = 0;
    if (sampleRate <= 0) count = 0;
    if (count <= 0 && _traceEmpty) return;

    const float keep = (float)std::exp(-std::max(dt, 0.0) / _persistence);
    // Energy per sample, normalised so brightness does not depend on the
    // sample rate or the afterglow time, and only mildly on panel size.
    const double side = _traceSide;
    const float energy = count > 0
        ? (float)(_brightness * 2.0 * side * std::sqrt(side) / (sampleRate * _persistence)) : 0.0f;
    const bool connect = _settings.drawMode != DrawModeDots;
    if (_gpu) {
        [self refreshTraceColours];
        _traceEmpty = !_gpu->frame(points, layers, count > 0 ? (size_t)count : 0, energy, keep,
                                   connect, dt, _persistence);
        return;
    }
    float remaining = 0.0f;
    for (int i = 0; i < layers; ++i) {
        remaining = std::max(remaining, _phosphor[i].decay(keep));
        if (count > 0) _phosphor[i].addTrace(points[i], (size_t)count, energy, connect);
        else _phosphor[i].breakTrace();
    }
    _traceEmpty = (count <= 0 && remaining <= 0.0f);

    [self presentTrace];
}

// The trace's colour table and band colours, rebuilt after a settings,
// appearance or colour space change. Returns whether the core runs hot.
- (bool)refreshTraceColours {
    // The white-hot core only reads as "brighter" on a dark background.
    const bool hotCore = [self isDarkAppearance];
    if (_lutDirty) {
        buildPhosphorLUT([self colors].trace, hotCore, _lut);
        [self matchPixels:_lut count:256];
        [self matchBandColours:[self colors].bands];
        if (_gpu) _gpu->setColours(_lut, _bandMatched, [self bandTrace], hotCore);
        _lutDirty = false;
    }
    return hotCore;
}

- (void)presentTrace {
    if (_traceEmpty) {
        _traceLayer.contents = nil;
        return;
    }
    const bool hotCore = [self refreshTraceColours];

    const size_t side = (size_t)_phosphor[0].side();
    NSMutableData *pixels = [NSMutableData dataWithLength:side * side * 4];
    if (!pixels) return;
    if ([self bandTrace]) {
        renderPhosphorBands(_phosphor, _bandMatched, hotCore, (uint8_t *)pixels.mutableBytes);
    } else {
        _phosphor[0].render((uint8_t *)pixels.mutableBytes, _lut);
    }

    CGDataProviderRef provider = CGDataProviderCreateWithCFData((__bridge CFDataRef)pixels);
    CGImageRef image = CGImageCreate(side, side, 8, 32, side * 4, _imageColorSpace,
                                     (CGBitmapInfo)kCGImageAlphaPremultipliedLast,
                                     provider, NULL, false, kCGRenderingIntentDefault);
    CGDataProviderRelease(provider);
    if (!image) return;
    _traceLayer.contents = (__bridge id)image;
    CGImageRelease(image);
}

#pragma mark - Correlation

- (void)setCorrelation:(float)wide
                silent:(bool)wideSilent
                 bands:(const float *)bands
           bandsSilent:(const bool *)bandsSilent {
    const bool inBands = _settings.correlationMode == CorrelationBands;
    for (int i = 0; i < CorrelationBars::kRows; ++i) {
        if (inBands) _bars.setTarget(i, bands[i], bandsSilent[i]);
        else _bars.setTarget(i, wide, i > 0 || wideSilent);
    }
}

#pragma mark - Drawing

- (ScopePicture)picture { return {_settings, [self colors], _layout}; }

- (void)drawRect:(NSRect)dirtyRect {
    kathos::ui::Canvas canvas([[NSGraphicsContext currentContext] CGContext]);
    drawStill(canvas, {self.bounds.size.width, self.bounds.size.height}, [self picture]);
}

// Drawn by the bars view in this view's coordinates.
- (void)drawBars {
    kathos::ui::Canvas canvas([[NSGraphicsContext currentContext] CGContext]);
    _bars.draw(canvas, [self picture], _negativeColor);
}

#pragma mark - Appearance changes

- (void)viewDidChangeEffectiveAppearance {
    [super viewDidChangeEffectiveAppearance];
    _lutDirty = true;
    [self updateNegativeColor];
    [self setNeedsDisplay:YES];
    [_barsView setNeedsDisplay:YES];
}

- (void)updateNegativeColor {
    [self.effectiveAppearance performAsCurrentDrawingAppearance:^{
        self->_negativeColor = kathos::ui::colourFrom([NSColor systemRedColor]);
    }];
}

#pragma mark - Mouse

- (BOOL)acceptsFirstMouse:(NSEvent *)event { return YES; }
- (BOOL)mouseDownCanMoveWindow { return NO; }

@end

namespace kathos::scope {

struct ScopeView::Native {
    KathosScopeView* view;
};

ScopeView::ScopeView(ui::Size size)
    : _native(std::make_unique<Native>(
          Native{[[KathosScopeView alloc] initWithFrame:NSMakeRect(0, 0, size.w, size.h)]})) {}

ScopeView::~ScopeView() = default;

void ScopeView::applySettings(const ScopeSettings& settings) { [_native->view applySettings:settings]; }

void ScopeView::advanceTrace(const float* xy, const float* const* bands, size_t count, double sampleRate, double dt) {
    [_native->view advanceTrace:xy
                          bands:bands
                          count:static_cast<NSInteger>(count)
                     sampleRate:sampleRate
                      deltaTime:dt];
}

void ScopeView::setCorrelation(float wide, bool wideSilent, const float* bands, const bool* bandsSilent) {
    [_native->view setCorrelation:wide silent:wideSilent bands:bands bandsSilent:bandsSilent];
}

void* ScopeView::native() const { return (__bridge void*)_native->view; }

} // namespace kathos::scope
