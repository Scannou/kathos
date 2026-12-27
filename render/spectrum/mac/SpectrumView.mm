//
//  SpectrumView.mm
//  kathos-render (ported from foo_jl_spectrum_mac SpectrumView.mm)
//

#include "kathos/render/SpectrumView.h"

#import "kathos/render/AnimatedView.h"
#import "kathos/render/ThemeColor.h"

#include "kathos/render/SpectrumPicture.h"

#include "SpectrumGpu.h"

#import <QuartzCore/QuartzCore.h>

#include <cstdlib>
#include <memory>

using namespace kathos::spectrum;
using kathos::ui::SpectrumGpu;

// The curves and bars go to the GPU (SpectrumGpu), the rest is drawn through the
// canvas and only when it changes; without Metal everything is.
@interface KathosSpectrumView : KathosAnimatedView
- (void)applySettings:(const SpectrumSettings &)settings;
- (void)setTopDb:(double)topDb;
- (void)setSampleRate:(double)rate;
- (void)setBars:(const float *)bars
         shadow:(const float *)shadow
          peaks:(const float *)peaks
           side:(const float *)side
          count:(NSInteger)count;
- (CGFloat)plotInsetRight;
- (NSInteger)autoBarCount;
- (BOOL)isGlowing;
@property (nonatomic, copy, nullable) void (^onClick)(void);
@end

// Hosts the GPU's layer. `drawHandler` runs once per screen update in which
// the view needs display, whoever asked for it and however often.
@interface KathosSpectrumTraceView : NSView
- (instancetype)initWithFrame:(NSRect)frame traceLayer:(CALayer *)layer;
@property (nonatomic, copy, nullable) void (^drawHandler)(void);
@end

@implementation KathosSpectrumTraceView {
    CALayer *_traceLayer;
}
- (instancetype)initWithFrame:(NSRect)frame traceLayer:(CALayer *)layer {
    self = [super initWithFrame:frame];
    if (self) {
        _traceLayer = layer;
        self.wantsLayer = YES;
        self.layerContentsRedrawPolicy = NSViewLayerContentsRedrawDuringViewResize;
    }
    return self;
}
- (CALayer *)makeBackingLayer {
    _traceLayer.delegate = (id<CALayerDelegate>)self;
    _traceLayer.needsDisplayOnBoundsChange = YES;
    return _traceLayer;
}
// AppKit does not call updateLayer for a Metal layer; the layer asks its
// delegate, this view, directly.
- (void)setNeedsDisplay:(BOOL)needsDisplay {
    if (needsDisplay) [_traceLayer setNeedsDisplay];
}
- (BOOL)isOpaque { return NO; }
- (NSView *)hitTest:(NSPoint)point { return nil; }   // the mouse is the spectrum view's
- (void)displayLayer:(CALayer *)layer {
    if (self.drawHandler) self.drawHandler();
}
@end

// What lies over the curves: the legend, the AUTO tag and the readout.
@interface KathosSpectrumOverlayView : NSView
@property (nonatomic, copy, nullable) void (^drawHandler)(void);
@end

@implementation KathosSpectrumOverlayView
- (BOOL)isOpaque { return NO; }
- (NSView *)hitTest:(NSPoint)point { return nil; }
- (void)drawRect:(NSRect)dirtyRect {
    if (self.drawHandler) self.drawHandler();
}
@end

// With the GPU three views share the work: this one draws the background,
// the grid and its labels, which only change with the settings, the size or
// auto gain; the trace view above it the curves and bars, every frame; the
// overlay on top the legend, the AUTO tag and the readout. Without the GPU
// this view draws it all.
@implementation KathosSpectrumView {
    std::unique_ptr<SpectrumGpu> _gpu;   // null: Core Graphics draws everything
    KathosSpectrumTraceView *_traceView;
    KathosSpectrumOverlayView *_overlayView;
    SpectrumPicture _picture;
    NSTrackingArea *_tracking;
}

- (instancetype)initWithFrame:(NSRect)frameRect {
    self = [super initWithFrame:frameRect];
    if (self) {
        self.wantsLayer = YES;
        __weak KathosSpectrumView *weakSelf = self;
        _picture.rightInset = [weakSelf](double natural) {
            KathosSpectrumView *view = weakSelf;
            return view ? [view rightInsetForNatural:natural] : natural;
        };
        if (!std::getenv("KATHOS_ANALYZER_CPU")) _gpu = SpectrumGpu::create();
        if (_gpu) {
            _traceView = [[KathosSpectrumTraceView alloc] initWithFrame:self.bounds traceLayer:_gpu->layer()];
            _traceView.autoresizingMask = NSViewWidthSizable | NSViewHeightSizable;
            _traceView.drawHandler = ^{ [weakSelf drawTrace]; };
            [self addSubview:_traceView];
            _overlayView = [[KathosSpectrumOverlayView alloc] initWithFrame:self.bounds];
            _overlayView.autoresizingMask = NSViewWidthSizable | NSViewHeightSizable;
            _overlayView.wantsLayer = YES;
            _overlayView.drawHandler = ^{ [weakSelf drawOverlay]; };
            [self addSubview:_overlayView];
        }
        _picture.setSize({self.bounds.size.width, self.bounds.size.height});
        [self updateAppearance];
        [self applySettings:SpectrumSettings{}];
    }
    return self;
}

- (BOOL)isFlipped { return NO; }  // origin bottom-left: bars grow upward

// Everything: the settings, the size, the colours or the scale changed. New
// levels and the mouse go through levelsChanged and hoverChanged.
- (void)setNeedsDisplay:(BOOL)needsDisplay {
    [super setNeedsDisplay:needsDisplay];
    if (!needsDisplay) return;
    _picture.layoutAgain();
    [_traceView setNeedsDisplay:YES];
    [_overlayView setNeedsDisplay:YES];
}

- (void)levelsChanged {
    if (!_gpu) { [super setNeedsDisplay:YES]; return; }
    [_traceView setNeedsDisplay:YES];
    if (_picture.hasMouse()) [_overlayView setNeedsDisplay:YES];   // the readout follows the levels
}

- (void)hoverChanged {
    if (_gpu) [_overlayView setNeedsDisplay:YES];
    else [super setNeedsDisplay:YES];
}

- (void)setFrameSize:(NSSize)newSize {
    [super setFrameSize:newSize];
    _picture.setSize({self.bounds.size.width, self.bounds.size.height});
    [self setNeedsDisplay:YES];
}

- (void)viewDidChangeBackingProperties {
    [super viewDidChangeBackingProperties];
    [self setNeedsDisplay:YES];
}

- (void)applySettings:(const SpectrumSettings &)settings {
    _picture.applySettings(settings);
    [self setNeedsDisplay:YES];
}

- (void)setSampleRate:(double)rate {
    if (_picture.setSampleRate(rate)) [self setNeedsDisplay:YES];
}

- (void)setTopDb:(double)topDb {
    if (_picture.setTopDb(topDb)) [self setNeedsDisplay:YES];
}

- (void)setBars:(const float *)bars
             shadow:(const float *)shadow
              peaks:(const float *)peaks
               side:(const float *)side
              count:(NSInteger)count {
    switch (_picture.setLevels(bars, shadow, peaks, side, static_cast<size_t>(MAX(count, 0)))) {
        case SpectrumPicture::Change::Everything: [self setNeedsDisplay:YES]; break;
        case SpectrumPicture::Change::Levels: [self levelsChanged]; break;
        case SpectrumPicture::Change::Nothing:
            // The readout under the mouse falls on, without new levels.
            if (_picture.hasMouse()) [self hoverChanged];
            break;
    }
}

- (BOOL)isGlowing { return _picture.glowing(); }

- (CGFloat)plotInsetRight { return _picture.insetRight(); }

- (NSInteger)autoBarCount { return _picture.autoBarCount(); }

#pragma mark - Drawing

// Without the GPU, or a screen, points are taken for pixels.
- (CGFloat)pixelsPerPoint {
    const CGFloat scale = self.window.backingScaleFactor;
    return scale > 0 ? scale : _gpu ? 2.0 : 1.0;
}

- (void)drawRect:(NSRect)dirtyRect {
    [self drawGuarded:^(kathos::ui::Canvas &canvas) {
        self->_picture.drawStill(canvas);
        if (self->_gpu) return;
        self->_picture.drawLevels(canvas, [self pixelsPerPoint], CACurrentMediaTime());
        self->_picture.drawOverlay(canvas, [self toolbar], CACurrentMediaTime());
    }];
}

- (void)drawOverlay {
    [self drawGuarded:^(kathos::ui::Canvas &canvas) {
        self->_picture.drawOverlay(canvas, [self toolbar], CACurrentMediaTime());
    }];
}

// The trace view's turn: the curves or bars, on the GPU.
- (void)drawTrace {
    if (!_gpu) return;
    @try {
        const SpectrumPlot *plot = _picture.plot();
        const CGFloat scale = [self pixelsPerPoint];
        // Colours in the window's own space: any other would be converted
        // with every frame.
        NSColorSpace *space = self.window.colorSpace;
        const bool usable = space.CGColorSpace && space.colorSpaceModel == NSColorSpaceModelRGB;
        _gpu->setColorSpace(usable ? space : [NSColorSpace displayP3ColorSpace]);
        _gpu->begin({self.bounds.size.width, self.bounds.size.height}, scale, plot ? plot->rect() : kathos::ui::Rect{},
                    plot && plot->vertical);
        _picture.drawLevels(*_gpu, scale, CACurrentMediaTime());
        _gpu->end();
    } @catch (NSException *e) {
        NSLog(@"Kathos Analyzer: drawing failed: %@", e);
    }
}

// Run a drawing step in the current context. An exception must not leave
// drawRect: - AppKit swallows it in the middle of its display transaction,
// which can corrupt memory and crash the host later. Log it and skip the
// frame instead.
- (void)drawGuarded:(void (^)(kathos::ui::Canvas &canvas))draw {
    CGContextRef ctx = [[NSGraphicsContext currentContext] CGContext];
    CGContextSaveGState(ctx);
    @try {
        kathos::ui::Canvas canvas(ctx);
        draw(canvas);
    } @catch (NSException *e) {
        NSLog(@"Kathos Analyzer: drawing failed: %@", e);
    }
    CGContextRestoreGState(ctx);
}

- (kathos::ui::Rect)toolbar {
    const NSRect t = self.toolbarRect;
    return {t.origin.x, t.origin.y, t.size.width, t.size.height};
}

- (void)viewDidMoveToWindow {
    [super viewDidMoveToWindow];
    [self mouseGone];   // no mouseExited: when the view changes windows
}

- (void)viewDidHide {
    [super viewDidHide];
    [self mouseGone];   // nor when it is hidden
}

#pragma mark - Appearance changes

- (void)viewDidChangeEffectiveAppearance {
    [super viewDidChangeEffectiveAppearance];
    [self updateAppearance];
    [self setNeedsDisplay:YES];
}

- (void)updateAppearance {
    __block kathos::ui::Colour hint;
    [self.effectiveAppearance performAsCurrentDrawingAppearance:^{
        hint = kathos::ui::colourFrom([NSColor tertiaryLabelColor]);
    }];
    _picture.setAppearance([self isDarkAppearance], hint);
}

#pragma mark - Mouse

- (BOOL)acceptsFirstMouse:(NSEvent *)event { return YES; }
- (BOOL)mouseDownCanMoveWindow { return NO; }

- (void)mouseDown:(NSEvent *)event {
    const NSEventModifierFlags mods = event.modifierFlags & NSEventModifierFlagDeviceIndependentFlagsMask;
    if (mods == 0 && self.onClick) {
        self.onClick();
        return;
    }
    [super mouseDown:event];
}

// The readout follows the mouse while it is over the view.
- (void)updateTrackingAreas {
    [super updateTrackingAreas];
    if (_tracking) [self removeTrackingArea:_tracking];
    _tracking = [[NSTrackingArea alloc]
        initWithRect:NSZeroRect
             options:NSTrackingMouseEnteredAndExited | NSTrackingMouseMoved | NSTrackingActiveAlways |
                     NSTrackingInVisibleRect
               owner:self
            userInfo:nil];
    [self addTrackingArea:_tracking];
    // Rebuilt after layout changes, which can move the view from under a
    // still mouse without a mouseExited:.
    if (_picture.hasMouse() && self.window) {
        const NSPoint p = [self convertPoint:self.window.mouseLocationOutsideOfEventStream fromView:nil];
        if (!NSPointInRect(p, self.bounds)) {
            _picture.setMouse(std::nullopt);
            [self hoverChanged];
        }
    }
}

- (void)mouseAt:(NSEvent *)event {
    const NSPoint p = [self convertPoint:event.locationInWindow fromView:nil];
    _picture.setMouse(kathos::ui::Point{p.x, p.y});
    [self hoverChanged];
}

- (void)mouseGone {
    _picture.setMouse(std::nullopt);
    _picture.resetReadout();
    [self hoverChanged];
}

- (void)mouseEntered:(NSEvent *)event {
    _picture.resetReadout();
    [self mouseAt:event];
    [super mouseEntered:event];
}

- (void)mouseMoved:(NSEvent *)event {
    [self mouseAt:event];
    [super mouseMoved:event];
}

- (void)mouseExited:(NSEvent *)event {
    [self mouseGone];
    [super mouseExited:event];
}

@end

namespace kathos::spectrum {

struct SpectrumView::Native {
    KathosSpectrumView* view;
};

SpectrumView::SpectrumView(ui::Size size)
    : _native(std::make_unique<Native>(
          Native{[[KathosSpectrumView alloc] initWithFrame:NSMakeRect(0, 0, size.w, size.h)]})) {}

// The system's view can outlive this one.
SpectrumView::~SpectrumView() { _native->view.onClick = nil; }

void SpectrumView::applySettings(const SpectrumSettings& settings) { [_native->view applySettings:settings]; }
void SpectrumView::setTopDb(double topDb) { [_native->view setTopDb:topDb]; }
void SpectrumView::setSampleRate(double rate) { [_native->view setSampleRate:rate]; }

void SpectrumView::setBars(const float* bars, const float* shadow, const float* peaks, const float* side,
                           size_t count) {
    [_native->view setBars:bars shadow:shadow peaks:peaks side:side count:static_cast<NSInteger>(count)];
}

double SpectrumView::plotInsetRight() const { return [_native->view plotInsetRight]; }
int SpectrumView::autoBarCount() const { return static_cast<int>([_native->view autoBarCount]); }
bool SpectrumView::glowing() const { return [_native->view isGlowing]; }
void SpectrumView::setOnClick(std::function<void()> run) { _native->view.onClick = ^{ run(); }; }
void* SpectrumView::native() const { return (__bridge void*)_native->view; }

} // namespace kathos::spectrum
