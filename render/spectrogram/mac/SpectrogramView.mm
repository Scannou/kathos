//
//  SpectrogramView.mm
//  kathos-render (ported from foo_jl_spectrogram_mac SpectrogramView.mm)
//

#include "kathos/render/SpectrogramView.h"

#import "kathos/render/AnimatedView.h"
#import "kathos/render/ThemeColor.h"

#include "kathos/render/SpectrogramPicture.h"
#include "kathos/render/SpectrogramStrip.h"

#import <QuartzCore/QuartzCore.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <deque>

using namespace kathos::spectrogram;

namespace {
    // A new plot size along the frequency axis is adopted once it has held this long. Until then the
    // existing tiles stretch, instead of a new tile per resize step.
    const CFTimeInterval kResizeSettle = 0.25;

    void releasePixels(void *, const void *data, size_t) {
        free((void *)data);
    }
}

// The columns move across the plot as Core Animation tile layers. A time-axis
// source while it scrolls sideways towards the right (vertical orientation, not
// reversed): a Kathos Tuner history can line up with it.
@interface KathosSpectrogramView : KathosAnimatedView <KathosTimeAxisSource>
- (void)applySettings:(const SpectrogramSettings &)settings;
- (void)setTopDb:(double)topDb;
- (NSInteger)plotRows;
- (CGFloat)columnsPerPoint;
- (CGFloat)plotInsetRight;
- (void)appendColumn:(const float *)levels rows:(NSInteger)rows;
- (void)flushWithPhase:(CGFloat)phase;
@end

// Layer-hosting view holding the tile layers.
@interface KathosSpectrogramPlotView : NSView
@end

@implementation KathosSpectrogramPlotView
- (instancetype)initWithFrame:(NSRect)frameRect {
    self = [super initWithFrame:frameRect];
    if (self) {
        CALayer *root = [CALayer layer];
        root.masksToBounds = YES;
        // Adding or removing a sublayer would otherwise cross-fade the whole
        // picture for a quarter second each time a tile starts.
        root.actions = @{ @"sublayers": [NSNull null] };
        self.layer = root;
        self.wantsLayer = YES;
        // Views stopped clipping by default with the macOS 14 SDK, and the
        // view's setting overrides the layer's: older tiles would draw over
        // the labels beside or below the plot.
        if (@available(macOS 14.0, *)) self.clipsToBounds = YES;
    }
    return self;
}
- (NSView *)hitTest:(NSPoint)point { return nil; }
@end

// Transparent view above the plot for what lies over the picture
// (SpectrogramPicture).
@interface KathosSpectrogramOverlayView : NSView
@property (nonatomic, copy, nullable) void (^drawHandler)(void);
@end

@implementation KathosSpectrogramOverlayView
- (BOOL)isOpaque { return NO; }
- (NSView *)hitTest:(NSPoint)point { return nil; }
- (void)drawRect:(NSRect)dirtyRect {
    if (self.drawHandler) self.drawHandler();
}
@end

@implementation KathosSpectrogramView {
    KathosSpectrogramPlotView *_plotView;
    KathosSpectrogramOverlayView *_overlayView;

    SpectrogramPicture _picture;
    SpectrogramStrip _strip;
    std::deque<CALayer *> _tileLayers;   // of _strip's tiles, in the same order
    CGFloat  _phase;                // sub-column shift of the picture, 0..1
    CGColorSpaceRef _colorSpace;    // the LUT's: Display P3 or sRGB (isDisplayP3Map)
    uint32_t _tileLut[kLutSize];    // the LUT matched to _tileColorSpace
    CGColorSpaceRef _tileColorSpace; // the window's, or _colorSpace without a window

    NSInteger _rows;                // rows columns are rendered at
    NSInteger _wantedRows;          // rows the current plot height asks for
    CFTimeInterval _wantedSince;
}

- (instancetype)initWithFrame:(NSRect)frameRect {
    self = [super initWithFrame:frameRect];
    if (self) {
        self.wantsLayer = YES;

        _plotView = [[KathosSpectrogramPlotView alloc] initWithFrame:self.bounds];
        [self addSubview:_plotView];

        _overlayView = [[KathosSpectrogramOverlayView alloc] initWithFrame:self.bounds];
        __weak KathosSpectrogramView *weakSelf = self;
        _overlayView.drawHandler = ^{ [weakSelf drawOverlay]; };
        [self addSubview:_overlayView];

        _picture.rightInset = [weakSelf](double natural) {
            KathosSpectrogramView *view = weakSelf;
            return view ? [view rightInsetForNatural:natural] : natural;
        };
        _picture.setAppearance([self isDarkAppearance]);
        [self applySettings:SpectrogramSettings{}];
    }
    return self;
}

- (void)dealloc {
    if (_colorSpace) CGColorSpaceRelease(_colorSpace);
    if (_tileColorSpace) CGColorSpaceRelease(_tileColorSpace);
}

- (BOOL)isFlipped { return NO; }  // origin bottom-left: frequency grows upward / rightward

- (void)applySettings:(const SpectrogramSettings &)settings {
    const SpectrogramSettings old = _picture.settings();
    _picture.applySettings(settings);
    const SpectrogramSettings &s = _picture.settings();
    // History drawn under another frequency mapping or layout would sit at the
    // wrong place against the new axis.
    if (s.freqScale != old.freqScale || s.minHz != old.minHz || s.maxHz != old.maxHz ||
        s.orientation != old.orientation || s.reverseScroll != old.reverseScroll) {
        [self clear];
    }

    if (_colorSpace) CGColorSpaceRelease(_colorSpace);
    _colorSpace = isDisplayP3Map(s.colormap) ? kathos::ui::createThemeColorSpace() : CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    [self rebuildTileLut];

    // The not-yet-filled part of the plot reads as silence.
    const uint32_t floor = _picture.lut()[0];
    const CGFloat rgba[] = {((floor >> 16) & 0xFF) / 255.0, ((floor >> 8) & 0xFF) / 255.0, (floor & 0xFF) / 255.0, 1.0};
    CGColorRef silence = CGColorCreate(_colorSpace, rgba);
    _plotView.layer.backgroundColor = silence;
    CGColorRelease(silence);
    [self setNeedsDisplay:YES];

    [self layoutPlot];
}

- (BOOL)wantsUpdateLayer { return YES; }

- (void)updateLayer {
    self.layer.backgroundColor = kathos::ui::nsColor(_picture.background()).CGColor;
}

- (void)viewDidChangeEffectiveAppearance {
    [super viewDidChangeEffectiveAppearance];
    _picture.setAppearance([self isDarkAppearance]);
    [self setNeedsDisplay:YES];
    [_overlayView setNeedsDisplay:YES];
}

- (void)viewDidHide {
    [super viewDidHide];
    _picture.setProbe(std::nullopt);   // no mouseUp: when the view is hidden
}

// Tiles are filled from the LUT matched once to the window's colour space and
// tagged with it. A tile in any other space is colour-converted by Core
// Animation, on the main thread, every time it is uploaded.
- (void)rebuildTileLut {
    const uint32_t *lut = _picture.lut();
    std::copy(lut, lut + kLutSize, _tileLut);
    if (_tileColorSpace) CGColorSpaceRelease(_tileColorSpace);
    _tileColorSpace = CGColorSpaceRetain(_colorSpace);

    CGColorSpaceRef target = self.window.colorSpace.CGColorSpace;
    if (!target || !_colorSpace || CFEqual(target, _colorSpace)) return;

    // Draw the LUT as a one-row image into a bitmap in the window's space:
    // the same conversion Core Animation would apply to every tile.
    const CGBitmapInfo info = (CGBitmapInfo)kCGImageAlphaNoneSkipFirst | kCGBitmapByteOrder32Little;
    uint32_t matched[kLutSize];
    CGContextRef ctx = CGBitmapContextCreate(matched, kLutSize, 1, 8, kLutSize * sizeof(uint32_t), target, info);
    CGDataProviderRef provider = CGDataProviderCreateWithData(NULL, lut, sizeof(_tileLut), NULL);
    CGImageRef image = provider ? CGImageCreate(kLutSize, 1, 8, 32, kLutSize * sizeof(uint32_t), _colorSpace, info,
                                                provider, NULL, false, kCGRenderingIntentDefault) : NULL;
    if (ctx && image) {
        CGContextSetBlendMode(ctx, kCGBlendModeCopy);
        CGContextSetInterpolationQuality(ctx, kCGInterpolationNone);
        CGContextDrawImage(ctx, CGRectMake(0, 0, kLutSize, 1), image);
        for (int i = 0; i < kLutSize; ++i) _tileLut[i] = matched[i] | 0xFF000000u;
        CGColorSpaceRelease(_tileColorSpace);
        _tileColorSpace = CGColorSpaceRetain(target);
    }
    if (image) CGImageRelease(image);
    if (provider) CGDataProviderRelease(provider);
    if (ctx) CGContextRelease(ctx);
}

#pragma mark - Layout

- (void)layoutPlot {
    _picture.setSize({self.bounds.size.width, self.bounds.size.height});
    _picture.layout();
    _plotView.frame = [self plotRect];
    _overlayView.frame = self.bounds;

    const NSInteger wanted = (NSInteger)std::lround(_picture.frequencyLength() * [self columnsPerPoint]);
    if (wanted != _wantedRows) {
        _wantedRows = wanted;
        _wantedSince = CACurrentMediaTime();
    }

    [self positionTiles];
    [_overlayView setNeedsDisplay:YES];
}

- (NSRect)plotRect {
    const kathos::ui::Rect &p = _picture.plot();
    return NSMakeRect(p.x, p.y, p.w, p.h);
}

- (void)rightEdgeGroupChanged {
    [self layoutPlot];
}

#pragma mark - KathosTimeAxisSource

- (NSRect)timeAxisPlotInWindow {
    if (_picture.horizontal() || _picture.settings().reverseScroll || !self.window || _picture.plot().empty()) return NSZeroRect;
    return [self convertRect:[self plotRect] toView:nil];
}

- (double)timeAxisPointsPerSecond { return _picture.settings().scrollSpeed; }

- (void)setFrameSize:(NSSize)newSize {
    [super setFrameSize:newSize];
    [self layoutPlot];
}

- (void)viewDidMoveToWindow {
    [super viewDidMoveToWindow];
    _picture.setProbe(std::nullopt);   // no mouseUp: when the view changes windows
    [self rebuildTileLut];
    [self layoutPlot];
}

- (void)viewDidChangeBackingProperties {
    [super viewDidChangeBackingProperties];
    // Tiles hold device pixels; another scale factor means another density.
    // Another screen may also have another colour space.
    [self clear];
    [self rebuildTileLut];
    [self layoutPlot];
}

- (NSInteger)plotRows {
    if (_rows != _wantedRows &&
        (_rows == 0 || CACurrentMediaTime() - _wantedSince >= kResizeSettle)) {
        _rows = _wantedRows;
    }
    return _rows;
}

- (CGFloat)columnsPerPoint {
    const CGFloat scale = [self convertSizeToBacking:NSMakeSize(1.0, 1.0)].width;
    return scale > 0.0 ? scale : 1.0;
}

- (void)setTopDb:(double)topDb {
    if (_picture.setTopDb(topDb)) [_overlayView setNeedsDisplay:YES];
}

- (CGFloat)plotInsetRight {
    return _picture.insetRight();
}

#pragma mark - Tiles

- (void)appendColumn:(const float *)levels rows:(NSInteger)rows {
    if (!_strip.append(levels, (int)rows, _tileLut)) return;
    CALayer *layer = [CALayer layer];
    layer.anchorPoint = CGPointZero;
    layer.opaque = YES;
    layer.contentsGravity = kCAGravityResize;
    layer.actions = @{ @"position": [NSNull null], @"bounds": [NSNull null], @"contents": [NSNull null],
                       @"onOrderIn": [NSNull null], @"onOrderOut": [NSNull null] };
    [CATransaction begin];
    [CATransaction setDisableActions:YES];
    [_plotView.layer addSublayer:layer];
    [CATransaction commit];
    _tileLayers.push_back(layer);
}

// Hand the tile's filled columns to its layer as an image.
- (void)uploadTile:(size_t)index {
    const SpectrogramStrip::Tile &tile = _strip.tiles()[index];
    const bool horizontal = _picture.horizontal();
    const size_t n = (size_t)tile.count, rows = (size_t)tile.rows;
    const size_t w = horizontal ? rows : n, h = horizontal ? n : rows;
    const size_t bytes = w * h * sizeof(uint32_t);
    uint32_t *image = (uint32_t *)std::malloc(bytes);
    if (!image) return;
    _strip.takeImage(index, horizontal, _picture.settings().reverseScroll, image);

    CGDataProviderRef provider = CGDataProviderCreateWithData(NULL, image, bytes, releasePixels);
    CGImageRef cgImage = CGImageCreate(w, h, 8, 32, w * sizeof(uint32_t), _tileColorSpace,
                                       (CGBitmapInfo)kCGImageAlphaNoneSkipFirst | kCGBitmapByteOrder32Little,
                                       provider, NULL, false, kCGRenderingIntentDefault);
    CGDataProviderRelease(provider);
    _tileLayers[index].contents = (__bridge id)cgImage;
    CGImageRelease(cgImage);
}

- (void)flushWithPhase:(CGFloat)phase {
    _phase = phase;
    [CATransaction begin];
    [CATransaction setDisableActions:YES];
    for (size_t i = 0; i < _strip.tiles().size(); ++i) {
        if (_strip.tiles()[i].changed) [self uploadTile:i];
    }
    [self positionTiles];
    [CATransaction commit];
}

- (void)positionTiles {
    const CGFloat scale = [self columnsPerPoint];
    const int64_t columns = std::llround(_picture.timeLength() * scale);
    for (size_t passed = _strip.dropPassed(columns); passed > 0; --passed) {
        [_tileLayers.front() removeFromSuperlayer];
        _tileLayers.pop_front();
    }
    const kathos::ui::Rect &plot = _picture.plot();
    for (size_t i = 0; i < _tileLayers.size(); ++i) {
        const SpectrogramStrip::Place at = _strip.place(_strip.tiles()[i], columns, _phase, _picture.settings().reverseScroll);
        _tileLayers[i].frame = _picture.horizontal() ? CGRectMake(0.0, at.from / scale, plot.w, at.length / scale)
                                                     : CGRectMake(at.from / scale, 0.0, at.length / scale, plot.h);
    }
}

- (void)clear {
    [CATransaction begin];
    [CATransaction setDisableActions:YES];
    for (CALayer *layer : _tileLayers) [layer removeFromSuperlayer];
    [CATransaction commit];
    _tileLayers.clear();
    _strip.clear();
    _phase = 0.0;
}

#pragma mark - Drawing

- (void)drawOverlay {
    kathos::ui::Canvas canvas([[NSGraphicsContext currentContext] CGContext]);
    const NSRect t = self.toolbarRect;
    _picture.drawOverlay(canvas, {t.origin.x, t.origin.y, t.size.width, t.size.height});
}

#pragma mark - Mouse

- (BOOL)acceptsFirstMouse:(NSEvent *)event { return YES; }
- (BOOL)mouseDownCanMoveWindow { return NO; }

- (void)probeAt:(NSEvent *)event {
    const NSPoint p = [self convertPoint:event.locationInWindow fromView:nil];
    _picture.setProbe(kathos::ui::Point{p.x, p.y});
    [_overlayView setNeedsDisplay:YES];
}

// Hold the left button to read the frequency under the cursor; drag to scrub.
- (void)mouseDown:(NSEvent *)event {
    if (event.modifierFlags & NSEventModifierFlagControl) {
        [self rightMouseDown:event];  // ctrl-click opens the editor's menu
        return;
    }
    [self probeAt:event];
}

- (void)mouseDragged:(NSEvent *)event {
    if (_picture.probing()) [self probeAt:event];
}

- (void)mouseUp:(NSEvent *)event {
    if (!_picture.probing()) return;
    _picture.setProbe(std::nullopt);
    [_overlayView setNeedsDisplay:YES];
}

@end

namespace kathos::spectrogram {

struct SpectrogramView::Native {
    KathosSpectrogramView* view;
};

SpectrogramView::SpectrogramView(ui::Size size)
    : _native(std::make_unique<Native>(
          Native{[[KathosSpectrogramView alloc] initWithFrame:NSMakeRect(0, 0, size.w, size.h)]})) {}

SpectrogramView::~SpectrogramView() = default;

void SpectrogramView::applySettings(const SpectrogramSettings& settings) { [_native->view applySettings:settings]; }
void SpectrogramView::setTopDb(double topDb) { [_native->view setTopDb:topDb]; }
int SpectrogramView::plotRows() { return static_cast<int>([_native->view plotRows]); }
double SpectrogramView::columnsPerPoint() const { return [_native->view columnsPerPoint]; }
double SpectrogramView::plotInsetRight() const { return [_native->view plotInsetRight]; }
void SpectrogramView::appendColumn(const float* levels, int rows) { [_native->view appendColumn:levels rows:rows]; }
void SpectrogramView::flush(double phase) { [_native->view flushWithPhase:phase]; }
void* SpectrogramView::native() const { return (__bridge void*)_native->view; }

} // namespace kathos::spectrogram
