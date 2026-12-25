//
//  SpectrumView.mm
//  kathos-render (ported from foo_jl_spectrum_mac SpectrumView.mm)
//

#import "kathos/render/SpectrumView.h"

#import "kathos/render/AutoTag.h"
#import "kathos/render/ThemeColor.h"

#include "SpectrumGpu.h"

#import <QuartzCore/QuartzCore.h>

#include <kathos/core/AutoTop.h>
#include <kathos/pitch/Notes.h>
#include <kathos/spectrum/BandMap.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <memory>
#include <vector>

// LED afterglow: brightness steps it fades out in (see drawBarsBase).
static constexpr int kLedGlowLevels = 8;   // brightness steps it fades out in

using namespace kathos::spectrum;
using kathos::ui::SpectrumGpu;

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
    std::vector<float> _samples;         // a curve or stripes for the GPU, reused

    std::vector<float> _bars;
    std::vector<float> _shadow;
    std::vector<float> _peaks;
    std::vector<float> _side;   // side channel in Mid + side mode, else empty

    // Cached settings (refreshed via applySettings:)
    double   _slopeDbPerOct;  // the display's tilt around 1 kHz; the readout takes it out
    int      _barStyle;
    int      _drawMode;
    int      _curveStyle;  // kathos::spectrum::CurveStyle
    int      _colorBarBrightness;  // strength of the loudest color bar, %
    bool     _vertical;
    bool     _autoBars;
    int      _gapPercent;
    double   _cfgMinHz;    // configured range (1/3-octave bars: their outer edges)
    double   _cfgMaxHz;
    int      _thirdOctaveFirst; // 1/3-octave bars: first band's index into kThirdOctaveNames; else -1
    double   _sampleRate;  // of the audio shown; 0 until known
    double   _minHz;       // range drawn: the configured one, limited to Nyquist
    double   _maxHz;
    int      _freqScale;   // kathos::spectrum::FreqScale

    // Plot geometry (set by layoutPlot). Frequency runs along one axis,
    // magnitude along the other, depending on orientation.
    BOOL     _layoutKnown;     // the geometry is up to date
    BOOL     _plotVisible;     // there are levels, and room to draw them
    BOOL     _drawDb;          // the dB guides are shown
    BOOL     _drawBarLabels;   // a label per bar instead of the frequency axis
    CGFloat  _dbColumn;        // dbColumnWidth, measured; < 0: not yet
    CGFloat  _pOx, _pOy;   // plot origin (left, bottom)
    CGFloat  _pFreq;       // pixels along the frequency axis
    CGFloat  _pMag;        // pixels along the magnitude axis
    bool     _peakHold;
    bool     _shadowFill;
    bool     _showDbGuides;
    double   _topDb;       // level at the top of the plot
    int      _rangeDb;     // dB from the top of the plot to the bottom
    bool     _autoTop;     // auto gain moves _topDb
    bool     _showAutoTag;
    bool     _showFreqAxis;
    bool     _showLegend;  // Live / Peak hold key in Curve mode
    CGFloat  _textSize;    // axis label size, pt (Text size)
    bool     _ledSegments; // Bars: split into LED segments
    bool     _showDbUnit;  // "dB" after the top dB label
    std::vector<double> _ledLit;  // when each segment of each bar was last lit (CACurrentMediaTime)
    NSInteger _ledBars, _ledSegs; // the grid _ledLit is laid out for
    BOOL     _ledGlowing;  // some segment still glows: keep drawing
    double   _ledGlowSeconds; // Afterglow; 0 = none
    std::array<std::vector<CGRect>, kLedGlowLevels> _ledGlowRects;   // per brightness step, reused
    int      _gridOpacity;
    uint32_t _barColorLight;
    uint32_t _bgColorLight;
    uint32_t _barColorDark;
    uint32_t _bgColorDark;
    uint32_t _gridColorLight;
    uint32_t _gridColorDark;

    // Per-bar frequency labels (bars mode). Text and sizes are cached per bar
    // count; lane layout is recomputed by layoutPlot from the plot length.
    NSArray<NSString *> *_barLabels;
    CGFloat  _barLabelMaxW;
    CGFloat  _barLabelH;
    NSInteger _blLanes;    // 1 or 2 staggered rows/columns
    NSInteger _blStride;   // label every Nth bar
    CGFloat  _blLaneSize;  // row height (horizontal) or column width (vertical)

    BOOL     _freqAxisDrawn;  // frequency labels are shown

    // Readout under the mouse while it is over the plot.
    BOOL     _hovering;
    NSPoint  _hoverPoint;
    // Its level holds still: it rises at once, stays, then glides down
    // (kReadoutHoldSeconds, kReadoutFallDbPerSec), so it can be read while
    // the music moves. Starts again when the mouse goes to another frequency.
    BOOL     _readoutHeld;      // _readoutLevel is valid
    CGFloat  _readoutT;         // frequency fraction it holds for
    CGFloat  _readoutLevel;     // 0..1
    double   _readoutPeakTime;  // when it last rose (CACurrentMediaTime)
    double   _readoutDrawn;     // the last frame it was drawn
    CGFloat  _readoutWidth;     // the box only grows while hovering, so it does not twitch
    NSTrackingArea *_tracking;
}

- (instancetype)initWithFrame:(NSRect)frameRect {
    self = [super initWithFrame:frameRect];
    if (self) {
        self.wantsLayer = YES;
        _dbColumn = -1.0;
        if (!std::getenv("KATHOS_ANALYZER_CPU")) _gpu = SpectrumGpu::create();
        if (_gpu) {
            __weak KathosSpectrumView *weakSelf = self;
            _traceView = [[KathosSpectrumTraceView alloc] initWithFrame:self.bounds traceLayer:_gpu->layer()];
            _traceView.autoresizingMask = NSViewWidthSizable | NSViewHeightSizable;
            _traceView.drawHandler = ^{ [weakSelf drawTrace]; };
            [self addSubview:_traceView];
            _overlayView = [[KathosSpectrumOverlayView alloc] initWithFrame:self.bounds];
            _overlayView.autoresizingMask = NSViewWidthSizable | NSViewHeightSizable;
            _overlayView.wantsLayer = YES;
            _overlayView.drawHandler = ^{ [weakSelf drawGuarded:^{ [weakSelf drawOverlay]; }]; };
            [self addSubview:_overlayView];
        }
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
    _layoutKnown = NO;
    _dbColumn = -1.0;
    [_traceView setNeedsDisplay:YES];
    [_overlayView setNeedsDisplay:YES];
}

- (void)levelsChanged {
    if (!_gpu) { [super setNeedsDisplay:YES]; return; }
    [_traceView setNeedsDisplay:YES];
    if (_hovering) [_overlayView setNeedsDisplay:YES];   // the readout follows the levels
}

- (void)hoverChanged {
    if (_gpu) [_overlayView setNeedsDisplay:YES];
    else [super setNeedsDisplay:YES];
}

- (void)setFrameSize:(NSSize)newSize {
    [super setFrameSize:newSize];
    [self setNeedsDisplay:YES];
}

- (void)viewDidChangeBackingProperties {
    [super viewDidChangeBackingProperties];
    [self setNeedsDisplay:YES];
}

- (void)applySettings:(const SpectrumSettings &)settings {
    const SpectrumSettings s = settings.sanitized();
    _barStyle      = s.barStyle;
    _drawMode      = s.drawMode;
    _curveStyle    = s.curveStyle;
    _colorBarBrightness = s.colorBarBrightness;
    _vertical      = s.orientation == OrientationVertical;
    _autoBars      = s.barCount == kBarCountAuto;
    _gapPercent    = s.gapPercent;
    _cfgMinHz      = s.minHz;
    _cfgMaxHz      = s.maxHz;
    _freqScale     = s.freqScale;
    _thirdOctaveFirst = -1;
    if (s.thirdOctaveBars()) {
        // The same bands as the analyzer (analyzerSettings), so the labels
        // and the readout line up with the bars.
        const ThirdOctaveRange r = thirdOctaveRange(s.minHz, s.maxHz);
        _cfgMinHz = r.loHz;
        _cfgMaxHz = r.hiHz;
        _freqScale = FreqScaleLog;
        _thirdOctaveFirst = r.first;
    }
    [self updateFrequencyRange];
    _peakHold      = s.peakHold;
    _shadowFill    = s.shadowFill;
    _showDbGuides  = s.showDbGuides;
    _topDb         = s.topDb;
    _rangeDb       = s.rangeDb;
    _slopeDbPerOct = s.slopeTenths / 10.0;
    _autoTop       = s.autoGain;
    _showAutoTag   = s.showAutoTag;
    _showFreqAxis  = s.showFreqAxis;
    _showLegend    = s.showLegend;
    _textSize      = s.textSize;
    _ledSegments   = s.ledSegments;
    _showDbUnit    = s.showDbUnit;
    _ledGlowSeconds = s.ledGlowMs / 1000.0;
    _gridOpacity   = s.gridOpacity;
    _barColorLight = s.light.bar;
    _bgColorLight  = s.light.background;
    _gridColorLight = s.light.grid;
    _barColorDark  = s.dark.bar;
    _bgColorDark   = s.dark.background;
    _gridColorDark = s.dark.grid;
    _barLabels = nil;  // frequency range or scale may have changed
    [self setNeedsDisplay:YES];
}

// The analyzer stops at half the sample rate (BandMap::build); the grid,
// labels and readout follow it so they line up with the curve.
- (void)updateFrequencyRange {
    const double nyquist = (_sampleRate > 0 ? _sampleRate : 48000.0) * 0.5;
    _minHz = std::min<double>(_cfgMinHz, nyquist - 1);
    _maxHz = std::min<double>(_cfgMaxHz, nyquist);
}

- (void)setSampleRate:(double)rate {
    if (rate == _sampleRate) return;
    _sampleRate = rate;
    [self updateFrequencyRange];
    _barLabels = nil;
    [self setNeedsDisplay:YES];
}

- (void)setTopDb:(double)topDb {
    if (topDb == _topDb) return;
    _topDb = topDb;
    [self setNeedsDisplay:YES];
}

- (void)setBars:(const float *)bars
             shadow:(const float *)shadow
              peaks:(const float *)peaks
               side:(const float *)side
              count:(NSInteger)count {
    if (count < 0) count = 0;
    // The same levels again (silence, or a peak line held over it): the
    // picture stands. Segments still glowing fade on, and the readout under
    // the mouse falls on, without new levels.
    const auto same = [count](const std::vector<float> &shown, const float *next) {
        return next ? shown.size() == (size_t)count && std::equal(shown.begin(), shown.end(), next) : shown.empty();
    };
    if (count > 0 && !_ledGlowing && same(_bars, bars) && same(_shadow, shadow) && same(_peaks, peaks) &&
        same(_side, side)) {
        if (_hovering) [self hoverChanged];
        return;
    }
    const bool relayout = (size_t)count != _bars.size();
    _bars.assign(bars, bars + count);
    _shadow.assign(shadow, shadow + count);
    _peaks.assign(peaks, peaks + count);
    if (side) _side.assign(side, side + count);
    else      _side.clear();
    if (relayout) [self setNeedsDisplay:YES];
    else [self levelsChanged];
}

#pragma mark - Color helpers

// `a`, or `b` when `a` is nil (AppKit returns nil for colors and fonts it
// cannot make).
template <class T>
static T *orElse(T *a, T *b) { return a != nil ? a : b; }

// Theme colours are Display P3 (ThemeColor.h).
using kathos::ui::colorFromARGB;

// Mix in Display P3. blendedColorWithFraction: may convert to a
// standard-gamut space first, which would clip saturated theme colours.
// nil when it cannot convert the colors.
static NSColor *blendP3(NSColor *a, CGFloat fraction, NSColor *b) {
    NSColorSpace *p3 = [NSColorSpace displayP3ColorSpace];
    NSColor *x = [a colorUsingColorSpace:p3], *y = [b colorUsingColorSpace:p3];
    if (!x || !y) return nil;
    const CGFloat t = fraction < 0 ? 0 : (fraction > 1 ? 1 : fraction);
    return [NSColor colorWithDisplayP3Red:x.redComponent + (y.redComponent - x.redComponent) * t
                                    green:x.greenComponent + (y.greenComponent - x.greenComponent) * t
                                     blue:x.blueComponent + (y.blueComponent - x.blueComponent) * t
                                    alpha:x.alphaComponent + (y.alphaComponent - x.alphaComponent) * t];
}

// HSB colour built in sRGB terms, its numbers then read as Display P3 like
// every other theme colour. nil when it cannot be converted.
static NSColor *hueColorP3(CGFloat h, CGFloat s, CGFloat b) {
    NSColor *rgb = [[NSColor colorWithHue:h saturation:s brightness:b alpha:1.0]
                    colorUsingColorSpace:[NSColorSpace sRGBColorSpace]];
    if (!rgb) return nil;
    return [NSColor colorWithDisplayP3Red:rgb.redComponent green:rgb.greenComponent blue:rgb.blueComponent alpha:1.0];
}

// Two-colour gradient interpolated in Display P3.
static NSGradient *gradientP3(NSColor *from, NSColor *to) {
    const CGFloat locations[2] = {0.0, 1.0};
    return [[NSGradient alloc] initWithColors:@[from, to] atLocations:locations
                                   colorSpace:[NSColorSpace displayP3ColorSpace]];
}

- (NSColor *)barColor {
    return colorFromARGB([self isDarkAppearance] ? _barColorDark : _barColorLight);
}

- (NSColor *)bgColor {
    return colorFromARGB([self isDarkAppearance] ? _bgColorDark : _bgColorLight);
}

// Side-channel line: the bar colour's complementary hue, so it reads as a
// separate signal in every theme.
- (NSColor *)sideColor {
    NSColor *c = [[self barColor] colorUsingColorSpace:[NSColorSpace displayP3ColorSpace]];
    if (!c) return [NSColor systemOrangeColor];
    CGFloat h, s, b, a;
    [c getHue:&h saturation:&s brightness:&b alpha:&a];
    h += 0.5; if (h >= 1.0) h -= 1.0;
    return orElse(hueColorP3(h, MAX(s, 0.55), MAX(b, 0.75)), [NSColor systemOrangeColor]);
}

- (void)drawSideLine {
    if (_side.size() != _bars.size() || _side.empty()) return;
    [self strokeCurve:_side width:1.5 color:[self sideColor]];
}

- (NSColor *)gridColor {
    return colorFromARGB([self isDarkAppearance] ? _gridColorDark : _gridColorLight);
}

- (NSColor *)gridLineColor {
    CGFloat a = _gridOpacity / 100.0;
    if (a < 0) a = 0; else if (a > 1) a = 1;
    return [[self gridColor] colorWithAlphaComponent:a];
}

- (NSColor *)gridLabelColor {
    // Labels must stay readable whatever the grid looks like, so they do not
    // take the grid's color or opacity (a theme's grid is often a dark grey
    // meant to recede). They are the background pushed most of the way to
    // white, or to black on a light background. Opacity 0 still hides the
    // whole grid, labels included.
    if (_gridOpacity <= 0) return [NSColor clearColor];
    NSColor *bg = [[self bgColor] colorUsingColorSpace:[NSColorSpace displayP3ColorSpace]];
    if (!bg) return NSColor.secondaryLabelColor;
    return orElse(blendP3(bg, 0.62, [self inkColor]), NSColor.secondaryLabelColor);
}

// Labels at the decades (100, 1k, 10k), brighter so they are easy to find.
- (NSColor *)decadeLabelColor {
    if (_gridOpacity <= 0) return [NSColor clearColor];
    NSColor *bg = [[self bgColor] colorUsingColorSpace:[NSColorSpace displayP3ColorSpace]];
    if (!bg) return NSColor.labelColor;
    return orElse(blendP3(bg, 0.92, [self inkColor]), NSColor.labelColor);
}

// White on a dark background, black on a light one.
- (NSColor *)inkColor {
    NSColor *bg = [[self bgColor] colorUsingColorSpace:[NSColorSpace displayP3ColorSpace]];
    if (!bg) return NSColor.labelColor;
    const CGFloat luminance = 0.2126 * bg.redComponent + 0.7152 * bg.greenComponent + 0.0722 * bg.blueComponent;
    return luminance < 0.5 ? NSColor.whiteColor : NSColor.blackColor;
}

// Fraction 0..1 across the plot width for a given frequency, matching the
// analyzer's band mapping so gridlines line up with the bars.
- (CGFloat)fractionForHz:(double)f {
    const double lo = freqScalePos(_freqScale, _minHz);
    const double hi = freqScalePos(_freqScale, _maxHz);
    return (CGFloat)((freqScalePos(_freqScale, f) - lo) / (hi - lo));
}

// Inverse of fractionForHz:.
- (double)hzForFraction:(CGFloat)t {
    const double lo = freqScalePos(_freqScale, _minHz);
    const double hi = freqScalePos(_freqScale, _maxHz);
    return freqScaleHz(_freqScale, lo + (hi - lo) * t);
}

#pragma mark - Drawing

// Map a frequency fraction (0..1) and magnitude (0..1) to a screen point,
// honoring the current orientation. Uses the transient plot geometry.
- (CGPoint)mapF:(CGFloat)f mag:(CGFloat)m {
    if (_vertical) return CGPointMake(_pOx + m * _pMag, _pOy + f * _pFreq);
    return CGPointMake(_pOx + f * _pFreq, _pOy + m * _pMag);
}

// Axis labels: monospaced, large enough to read at a glance next to a busy
// spectrum. Decade labels are set heavier. The size is a setting (Text size);
// this is its default, and what the margins below are given for.
static const CGFloat kLabelFontSize = 11.0;
static const NSFontWeight kLabelWeight = NSFontWeightRegular;
static const NSFontWeight kDecadeLabelWeight = NSFontWeightSemibold;

static NSFont *labelFont(NSFontWeight weight, CGFloat size) {
    NSFont *f = [NSFont monospacedSystemFontOfSize:size weight:weight];
    if (!f) f = [NSFont monospacedDigitSystemFontOfSize:size weight:weight];
    return orElse(f, [NSFont systemFontOfSize:size]);
}

// Text attributes that tolerate a nil font or color. A nil value in a
// dictionary literal throws, and an exception thrown while AppKit draws the
// view is swallowed mid-transaction, which can corrupt memory and crash the
// host later on.
static NSDictionary *textAttrs(NSFont *font, NSColor *color) {
    NSMutableDictionary *d = [NSMutableDictionary dictionaryWithCapacity:2];
    d[NSFontAttributeName] = orElse(font, [NSFont systemFontOfSize:kLabelFontSize]);
    if (color) d[NSForegroundColorAttributeName] = color;
    return d;
}

// The magnitude axis needs a wide margin for "-80" labels; the frequency
// axis a thinner one. Which screen edge holds which depends on orientation.
// Beside a horizontal plot the dB column widens to its widest label.
static const CGFloat kDbThick = 42.0;    // along the magnitude axis
static const CGFloat kDbLabelGap = 6.0;  // plot edge to dB label
static const CGFloat kFreqThick = 22.0;  // along the frequency axis
// Empty border on each side of the view (the background still fills it).
// The plot runs to the left and top edges; the labels on the right and the
// bottom keep clear of the window edge.
static const CGFloat kMarginLeft = 0.0;
static const CGFloat kMarginTop = 0.0;
static const CGFloat kMarginRight = 4.0;
static const CGFloat kMarginBottom = 10.0;

// A vertical plot with no dB labels below it runs to the bottom edge too, so
// its frequency scale lines up with a Kathos Spectrogram beside it.
static CGFloat marginBottom(bool vertical, BOOL drawDb) {
    return vertical && !drawDb ? 0.0 : kMarginBottom;
}


// Frequency gridlines at these fractions of the grid opacity: the decades
// (100 Hz, 1 kHz, 10 kHz) stand out without glaring, the lines between them
// recede further. dB lines take the full opacity.
static const CGFloat kDecadeGridAlpha = 0.7;
static const CGFloat kMinorGridAlpha = 0.45;

// Curve mode: the live curve is the strong line; peak hold a thin, faded one
// in the same colour.
static const CGFloat kLiveLineWidth = 1.75;
static const CGFloat kPeakLineWidth = 1.0;
static const CGFloat kPeakLineAlpha = 0.45;

// Bars with LED segments: a segment every kLedPitch along the magnitude
// axis, kLedGap of it dark; unlit segments at this alpha of the bar color.
static const CGFloat kLedPitch = 4.0;
static const CGFloat kLedGap = 1.0;
static const CGFloat kLedUnlitAlpha = 0.08;
// The afterglow of a segment the level has left (LED segments): starts at
// this fraction of full brightness and is gone after the Afterglow time.
static const CGFloat kLedGlowStart = 0.34;

// Plot length along the frequency axis. Only the dB-label margin shortens it
// (the frequency-label margin runs across the other axis), so it is known
// before bar labels are laid out.
- (CGFloat)freqAxisLengthForSize:(NSSize)size drawDb:(BOOL *)drawDb drawFreq:(BOOL *)drawFreq {
    const CGFloat W = size.width - kMarginLeft - kMarginRight;
    const CGFloat H = size.height - kMarginTop - kMarginBottom;
    if (_vertical) {
        *drawDb   = _showDbGuides && (H > 50.0);   // dB labels along the bottom
        *drawFreq = _showFreqAxis && (W > 80.0);   // freq labels along the right
        const CGFloat h = size.height - kMarginTop - marginBottom(_vertical, *drawDb);
        return h - (*drawDb ? [self freqThick] : 0.0);
    }
    *drawDb   = _showDbGuides && (W > 80.0);       // dB labels along the right
    *drawFreq = _showFreqAxis && (H > 50.0);       // freq labels along the bottom
    return W - (*drawDb ? [self dbColumnWidth] : 0.0);
}

// The dB guides, top line first: (level, label). Numbers only, as on studio
// analyzers; the topmost line names the unit.
- (std::vector<std::pair<int, NSString *>>)dbGuides {
    return [self dbGuidesForTop:_topDb];
}

- (std::vector<std::pair<int, NSString *>>)dbGuidesForTop:(double)top {
    std::vector<std::pair<int, NSString *>> guides;
    const int range = _rangeDb;
    if (range <= 0) return guides;
    const double floorDb = top - range;
    const int step = range > 90 ? 20 : 10;
    const int startDb = static_cast<int>(std::floor(top / step) * step);   // at or below Top
    for (int db = startDb; db > floorDb; db -= step) {
        guides.emplace_back(db, db == startDb && _showDbUnit ? [NSString stringWithFormat:@"%d dB", db]
                                                             : [NSString stringWithFormat:@"%d", db]);
    }
    return guides;
}

// Wide enough for every label beside the horizontal plot, the unit included.
// With auto gain also for the lowest top it can reach (the longest numbers),
// so the plot does not change width as the top moves.
- (CGFloat)dbColumnWidth {
    if (_dbColumn < 0.0) _dbColumn = [self measureDbColumn];
    return _dbColumn;
}

- (CGFloat)measureDbColumn {
    NSDictionary *attrs = textAttrs(labelFont(kLabelWeight, _textSize), nil);
    CGFloat widest = 0;
    for (const auto &g : [self dbGuides]) widest = std::max(widest, [g.second sizeWithAttributes:attrs].width);
    if (_autoTop) {
        for (const auto &g : [self dbGuidesForTop:kathos::AutoTop::Settings{}.minTopDb]) {
            widest = std::max(widest, [g.second sizeWithAttributes:attrs].width);
        }
    }
    return std::max([self dbThick], std::ceil(kDbLabelGap + widest + 2.0));
}

// The label margins, grown with the text size.
- (CGFloat)dbThick { return std::ceil(kDbThick * _textSize / kLabelFontSize); }
- (CGFloat)freqThick { return std::ceil(kFreqThick * _textSize / kLabelFontSize); }

- (BOOL)isGlowing { return _ledGlowing; }

- (CGFloat)plotInsetRight {
    return std::max<CGFloat>(0.0, NSMaxX(self.bounds) - (_pOx + (_vertical ? _pMag : _pFreq)));
}

- (NSInteger)autoBarCount {
    BOOL drawDb, drawFreq;
    const CGFloat len = [self freqAxisLengthForSize:self.bounds.size drawDb:&drawDb drawFreq:&drawFreq];
    const double pitch = _drawMode == DrawModeCurve ? kCurvePointPitch : kAutoBarPitch;
    const NSInteger n = (NSInteger)std::floor(len / pitch);
    return std::max<NSInteger>(16, std::min<NSInteger>(n, kMaxBarCount));
}

- (void)drawRect:(NSRect)dirtyRect {
    [super drawRect:dirtyRect];
    [self drawGuarded:^{ [self drawSpectrum]; }];
}

// Run a drawing step in the current context. An exception must not leave
// drawRect: - AppKit swallows it in the middle of its display transaction,
// which can corrupt memory and crash the host later. Log it and skip the
// frame instead.
- (void)drawGuarded:(void (^)(void))draw {
    CGContextRef ctx = [[NSGraphicsContext currentContext] CGContext];
    CGContextSaveGState(ctx);
    @try {
        draw();
    } @catch (NSException *e) {
        NSLog(@"Kathos Analyzer: drawing failed: %@", e);
    }
    CGContextRestoreGState(ctx);
}

// Place the plot and its labels in the view. Measures text, so it runs when
// something changed, not every frame.
- (void)layoutPlot {
    if (_layoutKnown) return;
    _layoutKnown = YES;
    _plotVisible = NO;
    const CGRect bounds = self.bounds;
    // The layout below works inside the outer margin.
    const CGFloat W = bounds.size.width - kMarginLeft - kMarginRight;
    const NSInteger n = (NSInteger)_bars.size();
    if (n <= 0) return;

    BOOL drawDb, drawFreq;
    CGFloat rightMargin = 0, bottomMargin = 0;
    CGFloat freqLen = [self freqAxisLengthForSize:bounds.size
                                           drawDb:&drawDb
                                         drawFreq:&drawFreq];
    const CGFloat bottomEdge = marginBottom(_vertical, drawDb);
    const CGFloat H = bounds.size.height - kMarginTop - bottomEdge;
    if (_vertical) {
        bottomMargin = H - freqLen;
    } else {
        // In a Suite column the plot ends where the column's plots end; the
        // dB labels stay beside it, the rest is left empty on the right.
        rightMargin = W - freqLen;
        const CGFloat natural = kMarginRight + rightMargin;
        const CGFloat extra = std::max<CGFloat>(0.0, [self rightInsetForNatural:natural] - natural);
        rightMargin += extra;
        freqLen -= extra;
    }

    // The frequency-label margin does not change the plot's length along the
    // frequency axis, so bar labels can be laid out against that length first.
    const BOOL barLabels = drawFreq && _drawMode == DrawModeBars;
    CGFloat freqMargin = _vertical ? [self dbThick] : [self freqThick];
    if (barLabels) {
        if (freqLen <= 1.0) return;
        [self layoutBarLabelsForCount:n length:freqLen crossSpace:(_vertical ? W : H)];
        freqMargin = _blLanes * _blLaneSize + (_vertical ? 4.0 : 2.0);
    }
    if (drawFreq) {
        if (_vertical) rightMargin = freqMargin; else bottomMargin = freqMargin;
    }
    if (_vertical) {
        const CGFloat natural = kMarginRight + rightMargin;
        rightMargin += std::max<CGFloat>(0.0, [self rightInsetForNatural:natural] - natural);
    }

    // The plot runs to the view's top and loud end; the dB label at the loud
    // end is kept whole inside the view.
    const CGFloat plotW = W - rightMargin;
    const CGFloat plotH = H - bottomMargin;
    if (plotW <= 1.0 || plotH <= 1.0) return;

    _pOx = kMarginLeft;
    _pOy = bottomEdge + bottomMargin;
    _pFreq = _vertical ? plotH : plotW;
    _pMag  = _vertical ? plotW : plotH;
    _drawDb = drawDb;
    _drawBarLabels = barLabels;
    _freqAxisDrawn = drawFreq;
    _plotVisible = YES;
}

- (CGRect)plotRect {
    return CGRectMake(_pOx, _pOy, _vertical ? _pMag : _pFreq, _vertical ? _pFreq : _pMag);
}

// The background and the grid; without the GPU the rest on top of them.
- (void)drawSpectrum {
    CGContextRef ctx = [[NSGraphicsContext currentContext] CGContext];
    const CGRect bounds = self.bounds;
    CGContextSetFillColorWithColor(ctx, [self bgColor].CGColor);
    CGContextFillRect(ctx, bounds);

    [self layoutPlot];
    if (_bars.empty()) { [self drawPlaceholder:bounds]; return; }
    if (!_plotVisible) return;

    // Grid behind the spectrum. In bars mode the bars themselves mark the
    // frequency axis, so each gets a label instead of frequency gridlines.
    if (_drawBarLabels)      [self drawBarLabelsCount:(NSInteger)_bars.size()];
    else if (_freqAxisDrawn) [self drawFreqAxisInContext:ctx];
    if (_drawDb)             [self drawDbGuidesInContext:ctx];

    if (_gpu) return;
    [self drawLevels];
    [self drawOverlay];
}

// The trace view's turn: the curves or bars, on the GPU.
- (void)drawTrace {
    if (!_gpu) return;
    @try {
        [self layoutPlot];
        const CGFloat scale = self.window.backingScaleFactor > 0 ? self.window.backingScaleFactor : 2.0;
        // Colours in the window's own space: any other would be converted
        // with every frame.
        _gpu->setColorSpace([self traceColorSpace].CGColorSpace);
        _gpu->begin(self.bounds.size, scale, _plotVisible ? [self plotRect] : CGRectZero, _vertical);
        if (_plotVisible) [self drawLevels];
        _gpu->end();
    } @catch (NSException *e) {
        NSLog(@"Kathos Analyzer: drawing failed: %@", e);
    }
}

- (void)drawLevels {
    NSColor *base = [self barColor];
    const BOOL dark = [self isDarkAppearance];
    // blendP3 returns nil when it cannot convert the colors.
    NSColor *shadowColor = orElse(blendP3(base, 0.6, [NSColor grayColor]), base);
    NSColor *capColor = orElse(dark ? blendP3(base, 0.7, [NSColor whiteColor])
                                    : blendP3(base, 0.5, [NSColor blackColor]),
                               base);
    if (_drawMode == DrawModeCurve) [self drawCurveBase:base shadow:shadowColor];
    else [self drawBarsBase:base shadow:shadowColor cap:capColor count:(NSInteger)_bars.size()];
}

// Over the curves and bars.
- (void)drawOverlay {
    [self layoutPlot];
    if (!_plotVisible) return;
    if (_drawMode == DrawModeCurve && _curveStyle != CurveStyleColorBars) [self drawLegendBase:[self barColor]];
    if (_autoTop && _showAutoTag) {
        kathos::ui::drawAutoTag([self plotRect], [self gridLabelColor], [self bgColor], self.toolbarRect);
    }
    if (_hovering) [self drawReadoutInContext:[[NSGraphicsContext currentContext] CGContext]];
}

#pragma mark - GPU or Core Graphics

- (NSColorSpace *)traceColorSpace {
    NSColorSpace *space = self.window.colorSpace;
    return space.CGColorSpace && space.colorSpaceModel == NSColorSpaceModelRGB ? space
                                                                              : [NSColorSpace displayP3ColorSpace];
}

- (SpectrumGpu::Colour)traceColour:(NSColor *)color {
    NSColor *c = [color colorUsingColorSpace:[self traceColorSpace]];
    if (!c) return {};
    return {(float)c.redComponent, (float)c.greenComponent, (float)c.blueComponent, (float)c.alphaComponent};
}

// Rectangles of one colour, none overlapping another.
- (void)fillRects:(const std::vector<CGRect> &)rects color:(NSColor *)color {
    if (rects.empty()) return;
    if (_gpu) {
        const SpectrumGpu::Colour c = [self traceColour:color];
        for (const CGRect &r : rects) _gpu->addRect(r, c, c);
        return;
    }
    CGContextRef ctx = [[NSGraphicsContext currentContext] CGContext];
    CGContextSetFillColorWithColor(ctx, color.CGColor);
    CGContextFillRects(ctx, rects.data(), rects.size());
}

// The curve through `values` as the GPU's samples; the return value is its index.
- (int)addCurve:(const std::vector<float> &)values {
    [self sampleCurve:values];
    return _gpu->addCurve(_samples);
}

- (void)strokeCurve:(const std::vector<float> &)values width:(CGFloat)width color:(NSColor *)color {
    if (_gpu) {
        _gpu->addLine([self addCurve:values], width, [self traceColour:color]);
        return;
    }
    NSBezierPath *line = [self linePathForValues:values];
    line.lineWidth = width;
    line.lineJoinStyle = NSLineJoinStyleRound;
    [color setStroke];
    [line stroke];
}

// The area under the curve, from `bottom` at the floor to `top` at the
// curve's highest point.
- (void)fillUnderCurve:(const std::vector<float> &)values bottom:(NSColor *)bottom top:(NSColor *)top {
    if (_gpu) {
        const float highest = values.empty() ? 0.0f : *std::max_element(values.begin(), values.end());
        _gpu->addArea([self addCurve:values], [self traceColour:bottom], [self traceColour:top],
                      std::clamp(highest, 0.0f, 1.0f));
        return;
    }
    NSBezierPath *area = [self areaPathForValues:values];
    if (bottom == top) {
        [bottom setFill];
        [area fill];
    } else {
        [gradientP3(bottom, top) drawInBezierPath:area angle:(_vertical ? 0.0 : 90.0)];
    }
}

#pragma mark - Bars

- (void)drawBarsBase:(NSColor *)base
              shadow:(NSColor *)shadowColor
                 cap:(NSColor *)capColor
               count:(NSInteger)n {
    CGContextRef ctx = _gpu ? nullptr : [[NSGraphicsContext currentContext] CGContext];
    const CGFloat slot = _pFreq / (CGFloat)n;
    CGFloat gap = slot * (_gapPercent / 100.0);
    if (gap > slot - 1.0) gap = slot - 1.0;
    if (gap < 0) gap = 0;

    // Snap bar edges to device pixels. With narrow slots (e.g. "Auto" at
    // 2pt/bar) a fractional gap is antialiased into two faint pixels or
    // vanishes depending on its sub-pixel phase, so neighbouring bars look
    // fused in a repeating pattern. Any non-zero gap is at least 1px wide.
    const CGFloat scale = self.window.backingScaleFactor > 0 ? self.window.backingScaleFactor : 1.0;
    auto snap = [&](CGFloat v) { return std::round(v * scale) / scale; };
    const CGFloat px = 1.0 / scale;
    CGFloat gapSnapped = snap(gap);
    if (_gapPercent > 0 && gapSnapped < px) gapSnapped = px;
    const CGFloat gapLead = std::floor(gapSnapped * scale / 2.0) / scale;

    struct Span { CGFloat off, th; };
    std::vector<Span> spans((size_t)n);
    for (NSInteger i = 0; i < n; ++i) {
        const CGFloat a = snap((CGFloat)i * slot), b = snap((CGFloat)(i + 1) * slot);
        CGFloat off = a + gapLead, th = (b - a) - gapSnapped;
        if (th < px) { off = a; th = std::max(px, b - a); }  // too narrow for a gap
        spans[(size_t)i] = {off, th};
    }

    auto barRect = [&](NSInteger i, CGFloat m) {
        return [self barRectAtOffset:spans[(size_t)i].off thickness:spans[(size_t)i].th magnitude:m];
    };

    // LED segments: the bars and their shadow are drawn through stripes
    // across the magnitude axis, light whole segments only, and the unlit
    // segments glow faintly up to the top, as on a hardware analyzer.
    const bool led = _ledSegments && _pMag >= 2.0 * kLedPitch;
    const CGFloat pitch = std::max(2.0 * px, snap(kLedPitch));
    auto clamp01 = [&](float v) -> CGFloat {
        const CGFloat c = v < 0 ? 0 : (v > 1 ? 1 : v);
        if (!led || c <= 0) return c;
        return std::min<CGFloat>(1.0, std::ceil(c * _pMag / pitch - 0.05) * pitch / _pMag);
    };
    std::vector<CGRect> rects;   // one colour's bars
    rects.reserve((size_t)n);
    if (led) {
        const CGFloat dark = std::max(px, snap(kLedGap));
        if (_gpu) {
            _gpu->setLedStripes(pitch, pitch - dark);
        } else {
            std::vector<CGRect> stripes;
            for (CGFloat t = 0; t < _pMag; t += pitch) {
                const CGFloat lit = std::min(pitch - dark, _pMag - t);
                stripes.push_back(_vertical ? CGRectMake(_pOx + t, _pOy, lit, _pFreq)
                                            : CGRectMake(_pOx, _pOy + t, _pFreq, lit));
            }
            CGContextSaveGState(ctx);
            CGContextClipToRects(ctx, stripes.data(), stripes.size());
        }
        for (NSInteger i = 0; i < n; ++i) rects.push_back(barRect(i, 1.0));
        [self fillRects:rects color:[base colorWithAlphaComponent:kLedUnlitAlpha]];
    }

    // Each layer is drawn for all bars before the next (bars never overlap),
    // and single-colour layers go out as one path fill. With an "Auto" bar
    // count there can be ~1000 bars per frame.
    // With LED segments the shadow is an afterglow instead: a segment the
    // level has just left glows at kLedGlowStart of full brightness and fades
    // out over the Afterglow time, so a falling level trails off like a
    // phosphor.
    _ledGlowing = false;
    if (led && _ledGlowSeconds > 0) {
        const NSInteger segs = (NSInteger)std::ceil(_pMag / pitch);
        if (_ledBars != n || _ledSegs != segs) {
            _ledLit.assign((size_t)(n * segs), -1e9);
            _ledBars = n;
            _ledSegs = segs;
        }
        // The glow goes out in kLedGlowLevels steps: each step's segments
        // (neighbours in a bar merged into one rect) are filled at once.
        // A fill per segment, each through the stripe clip, cost more to
        // render than everything else in the frame together.
        for (auto &step : _ledGlowRects) step.clear();
        const double now = CACurrentMediaTime();
        for (NSInteger i = 0; i < n; ++i) {
            const NSInteger lit = std::min(segs, (NSInteger)std::lround(clamp01(_bars[i]) * _pMag / pitch));
            double *row = _ledLit.data() + i * segs;
            for (NSInteger s = 0; s < lit; ++s) row[s] = now;
            const CGFloat off = spans[(size_t)i].off, th = spans[(size_t)i].th;
            int runLevel = -1;
            NSInteger runStart = 0;
            const auto flush = [&](NSInteger end) {
                if (runLevel < 0) return;
                const CGFloat t = runStart * pitch, len = (end - runStart) * pitch;
                _ledGlowRects[(size_t)runLevel].push_back(_vertical ? CGRectMake(_pOx + t, _pOy + off, len, th)
                                                                    : CGRectMake(_pOx + off, _pOy + t, th, len));
            };
            for (NSInteger s = lit; s < segs; ++s) {
                const double age = now - row[s];
                int level = -1;
                if (age < _ledGlowSeconds) {
                    _ledGlowing = true;
                    level = std::min(kLedGlowLevels - 1, (int)((1.0 - age / _ledGlowSeconds) * kLedGlowLevels));
                }
                if (level != runLevel) {
                    flush(s);
                    runLevel = level;
                    runStart = s;
                }
            }
            flush(segs);
        }
        for (int level = 0; level < kLedGlowLevels; ++level) {
            const CGFloat glow = kLedGlowStart * (CGFloat)(level + 1) / kLedGlowLevels;
            const CGFloat alpha = kLedUnlitAlpha + (1.0 - kLedUnlitAlpha) * glow;
            [self fillRects:_ledGlowRects[(size_t)level] color:[base colorWithAlphaComponent:alpha]];
        }
    }
    if (_shadowFill && !led) {
        rects.clear();
        for (NSInteger i = 0; i < n; ++i) {
            const CGFloat sv = clamp01(_shadow[i]);
            if (sv > clamp01(_bars[i]) + 0.005) rects.push_back(barRect(i, sv));
        }
        [self fillRects:rects color:shadowColor];
    }

    if (_barStyle == BarStyleGradient) {
        NSColor *lo = orElse(blendP3(base, 0.55, [NSColor blackColor]), base);
        NSColor *hi = orElse(blendP3(base, 0.25, [NSColor whiteColor]), base);
        NSGradient *grad = gradientP3(lo, hi);
        const CGFloat angle = _vertical ? 0.0 : 90.0;  // along the magnitude axis
        const SpectrumGpu::Colour bottom = [self traceColour:lo], top = [self traceColour:hi];
        for (NSInteger i = 0; i < n; ++i) {
            const CGFloat bv = clamp01(_bars[i]);
            if (bv * _pMag < 1.0) continue;
            if (_gpu) _gpu->addRect(barRect(i, bv), bottom, top);
            else [grad drawInRect:barRect(i, bv) angle:angle];
        }
    } else if (_barStyle == BarStyleSpectrum) {
        const CGFloat brightness = [self isDarkAppearance] ? 1.0 : 0.9;
        for (NSInteger i = 0; i < n; ++i) {
            const CGFloat bv = clamp01(_bars[i]);
            if (bv * _pMag < 1.0) continue;
            CGFloat h = 0.66 - 0.75 * (CGFloat)i / (CGFloat)MAX(1, n - 1);
            if (h < 0) h = 0;
            NSColor *c = hueColorP3(h, 0.85, brightness);
            if (!c) continue;
            rects.assign(1, barRect(i, bv));
            [self fillRects:rects color:c];
        }
    } else {
        rects.clear();
        for (NSInteger i = 0; i < n; ++i) {
            const CGFloat bv = clamp01(_bars[i]);
            if (bv * _pMag >= 1.0) rects.push_back(barRect(i, bv));
        }
        [self fillRects:rects color:base];
    }
    if (led) {
        if (_gpu) _gpu->setLedStripes(0, 0);
        else CGContextRestoreGState(ctx);
    }

    [self drawSideLine];

    if (_peakHold) {
        rects.clear();
        for (NSInteger i = 0; i < n; ++i) {
            const CGFloat pv = clamp01(_peaks[i]);
            if (pv > 0.001)
                rects.push_back([self capRectAtOffset:spans[(size_t)i].off thickness:spans[(size_t)i].th magnitude:pv]);
        }
        [self fillRects:rects color:capColor];
    }
}

// A bar filled from the baseline (magnitude 0) to `m`, `th` thick along freq.
- (CGRect)barRectAtOffset:(CGFloat)off thickness:(CGFloat)th magnitude:(CGFloat)m {
    if (_vertical) return CGRectMake(_pOx, _pOy + off, m * _pMag, th);
    return CGRectMake(_pOx + off, _pOy, th, m * _pMag);
}

// A thin peak cap at magnitude `m`.
- (CGRect)capRectAtOffset:(CGFloat)off thickness:(CGFloat)th magnitude:(CGFloat)m {
    if (_vertical) return CGRectMake(_pOx + m * _pMag, _pOy + off, 2.0, th);
    return CGRectMake(_pOx + off, _pOy + m * _pMag, th, 2.0);
}

#pragma mark - Curve

- (void)drawCurveBase:(NSColor *)base shadow:(NSColor *)shadowColor {
    const BOOL colorBars = _curveStyle == CurveStyleColorBars || _curveStyle == CurveStyleLineColorBars;
    const BOOL hasLine = _curveStyle != CurveStyleColorBars;

    // Shadow area behind, then the fill, then the instantaneous curve and peak line.
    if (_shadowFill && !colorBars) {
        NSColor *shade = [shadowColor colorWithAlphaComponent:0.35];
        [self fillUnderCurve:_shadow bottom:shade top:shade];
    }

    if (colorBars) {
        // In the theme's own colour: one colour per theme. With a line the
        // stripes only fill the area under it.
        [self drawColorBarsColor:base underCurve:hasLine];
    } else if (_curveStyle == CurveStyleFilled) {
        [self fillUnderCurve:_bars bottom:[base colorWithAlphaComponent:0.10] top:[base colorWithAlphaComponent:0.65]];
    }
    [self drawSideLine];
    if (!hasLine) return;

    // Peak hold first, thin and faded, so the live curve on top is the one
    // the eye follows.
    if (_peakHold) {
        [self strokeCurve:_peaks width:kPeakLineWidth color:[base colorWithAlphaComponent:kPeakLineAlpha]];
    }
    [self strokeCurve:_bars width:kLiveLineWidth color:base];
}

// "Live" and "Peak hold" with their line styles, in the plot's top-left
// corner, so nothing has to be guessed. Left out where it would crowd.
- (void)drawLegendBase:(NSColor *)base {
    if (!_showLegend || _gridOpacity <= 0 || _pFreq < 280.0 || _pMag < 120.0) return;
    NSDictionary *attrs = textAttrs(labelFont(kLabelWeight, _textSize), [self gridLabelColor]);
    const CGFloat swatch = 16.0, gap = 6.0, spacing = 18.0;
    const CGFloat lineH = [@"Live" sizeWithAttributes:attrs].height;
    // Just below the loud end of the plot.
    const CGPoint corner = _vertical ? CGPointMake(_pOx + 10.0, _pOy + _pFreq - 10.0 - lineH)
                                     : CGPointMake(_pOx + 10.0, _pOy + _pMag - 10.0 - lineH);
    CGFloat x = corner.x;
    const auto entry = [&](NSString *text, CGFloat width, NSColor *color) {
        NSBezierPath *s = [NSBezierPath bezierPath];
        s.lineWidth = width;
        [s moveToPoint:NSMakePoint(x, corner.y + lineH / 2.0)];
        [s lineToPoint:NSMakePoint(x + swatch, corner.y + lineH / 2.0)];
        [color setStroke];
        [s stroke];
        x += swatch + gap;
        [text drawAtPoint:NSMakePoint(x, corner.y) withAttributes:attrs];
        x += [text sizeWithAttributes:attrs].width + spacing;
    };
    entry(@"Live", kLiveLineWidth, base);
    if (_peakHold) entry(@"Peak hold", kPeakLineWidth, [base colorWithAlphaComponent:kPeakLineAlpha]);
}

// Level (0..1 of the dB window) to stripe strength (0..1): the square of
// the level, as on MiniMeters. Loud bands stand out, and mid-level ones (most
// of a mix above the bass) still show; a steeper curve leaves only the bass.
static CGFloat colorBarStrength(CGFloat level) {
    if (level <= 0.0) return 0.0;
    const CGFloat x = MIN(1.0, level);
    return x * x;
}

// One stripe per band over the full magnitude range, in the high-contrast
// peak-line colour: the louder the band, the more opaque its stripe, so
// dominant frequencies stand out. The brightness setting caps how strong the
// loudest stripe gets. Drawn as a single gradient along the frequency axis
// with a stop at each band centre, which blends neighbouring bands smoothly.
- (void)drawColorBarsColor:(NSColor *)color underCurve:(BOOL)underCurve {
    const size_t n = _bars.size();
    if (n == 0) return;
    const CGFloat maxStrength = MIN(100, MAX(0, _colorBarBrightness)) / 100.0;
    if (_gpu) {
        const int under = underCurve ? [self addCurve:_bars] : -1;
        const int count = _gpu->sampleCount();
        _samples.resize((size_t)count);
        for (int s = 0; s < count; ++s) {
            // Between the two nearest band centres, as the gradient below.
            const CGFloat x = std::clamp<CGFloat>(_gpu->sampleFraction(s) * n - 0.5, 0.0, (CGFloat)(n - 1));
            const size_t i = (size_t)x, j = std::min(i + 1, n - 1);
            const CGFloat u = x - (CGFloat)i;
            _samples[(size_t)s] = (float)(maxStrength * (colorBarStrength(_bars[i]) * (1.0 - u) +
                                                         colorBarStrength(_bars[j]) * u));
        }
        _gpu->addStripes(_samples, under, [self traceColour:color]);
        return;
    }
    CGContextRef ctx = [[NSGraphicsContext currentContext] CGContext];
    NSColorSpace *p3 = [NSColorSpace displayP3ColorSpace];
    NSColor *h = [color colorUsingColorSpace:p3];
    if (!h) return;
    const CGFloat h3[3] = {h.redComponent, h.greenComponent, h.blueComponent};

    std::vector<CGFloat> comps(n * 4), locs(n);
    for (size_t i = 0; i < n; ++i) {
        const CGFloat a = maxStrength * colorBarStrength(_bars[i]);
        for (int c = 0; c < 3; ++c) comps[i * 4 + c] = h3[c];
        comps[i * 4 + 3] = a;
        locs[i] = ((CGFloat)i + 0.5) / (CGFloat)n;
    }
    CGGradientRef grad = CGGradientCreateWithColorComponents(p3.CGColorSpace, comps.data(), locs.data(), n);
    if (!grad) return;

    CGContextSaveGState(ctx);
    if (underCurve) [[self areaPathForValues:_bars] addClip];
    const CGPoint lo = [self mapF:0.0 mag:0.0], hi = [self mapF:1.0 mag:1.0];
    CGContextClipToRect(ctx, CGRectMake(lo.x, lo.y, hi.x - lo.x, hi.y - lo.y));
    CGContextDrawLinearGradient(ctx, grad, lo, [self mapF:1.0 mag:0.0], 0);
    CGContextRestoreGState(ctx);
    CGGradientRelease(grad);
}

// Curve knots sit at band centres ((i + 0.5) / n) so they line up with the
// frequency grid. The first and last bands are held flat out to the plot
// edges (0 and 1) so the curve spans the full width instead of stopping
// half a band short at each end. Knots are in (frequency, magnitude) space;
// mapF:mag: is affine, so Bezier control points map through it unchanged.
- (std::vector<CGPoint>)curveKnotsForValues:(const std::vector<float> &)v {
    std::vector<CGPoint> k;
    const NSInteger n = (NSInteger)v.size();
    if (n <= 0) return k;
    auto clamped = [&](NSInteger i) -> CGFloat {
        CGFloat m = v[i]; return m < 0 ? 0 : (m > 1 ? 1 : m);
    };
    k.reserve(n + 2);
    k.push_back(CGPointMake(0.0, clamped(0)));
    for (NSInteger i = 0; i < n; ++i) {
        k.push_back(CGPointMake(((CGFloat)i + 0.5) / n, clamped(i)));
    }
    k.push_back(CGPointMake(1.0, clamped(n - 1)));
    return k;
}

// Slopes of the smooth curve through the knots: Steffen's monotone cubic
// tangents. The curve never overshoots past neighbouring knots, so peaks stay
// where the data puts them and the curve cannot leave the 0..1 magnitude
// range.
static std::vector<CGFloat> curveTangents(const std::vector<CGPoint> &k) {
    const size_t n = k.size();
    std::vector<CGFloat> tangent(n, 0.0);
    if (n < 2) return tangent;
    std::vector<CGFloat> slope(n - 1);
    for (size_t i = 0; i + 1 < n; ++i) {
        const CGFloat h = k[i + 1].x - k[i].x;
        slope[i] = h > 0 ? (k[i + 1].y - k[i].y) / h : 0.0;
    }
    tangent[0] = slope[0];
    tangent[n - 1] = slope[n - 2];
    for (size_t i = 1; i + 1 < n; ++i) {
        const CGFloat s0 = slope[i - 1], s1 = slope[i];
        if (s0 * s1 <= 0) continue;  // local extremum or flat: zero tangent
        const CGFloat h0 = k[i].x - k[i - 1].x, h1 = k[i + 1].x - k[i].x;
        const CGFloat pm = (s0 * h1 + s1 * h0) / (h0 + h1);
        const CGFloat lim = std::min({std::fabs(s0), std::fabs(s1), 0.5 * std::fabs(pm)});
        tangent[i] = (s0 > 0 ? 2.0 : -2.0) * lim;
    }
    return tangent;
}

// The curve lies flat between two knots on the floor. A line leaves those
// spans out: it meets the floor and stops instead of tracing the plot's
// bottom edge where (or while) there is no signal.
static bool spanOnFloor(CGPoint a, CGPoint b) {
    static const CGFloat kFloor = 0.001;
    return a.y <= kFloor && b.y <= kFloor;
}

// The curve through `values` at each of the GPU's samples, into _samples:
// what appendSmoothCurve draws, spans on the floor marked as having no line.
- (void)sampleCurve:(const std::vector<float> &)values {
    const int count = _gpu->sampleCount();
    _samples.assign((size_t)count, SpectrumGpu::kNoLine);
    const std::vector<CGPoint> k = [self curveKnotsForValues:values];
    if (k.size() < 2) return;
    const std::vector<CGFloat> tangent = curveTangents(k);
    size_t i = 0;   // the span the sample is in
    for (int s = 0; s < count; ++s) {
        const CGFloat x = std::clamp(_gpu->sampleFraction(s), 0.0, 1.0);
        while (i + 2 < k.size() && x > k[i + 1].x) ++i;
        const CGPoint a = k[i], b = k[i + 1];
        const CGFloat h = b.x - a.x;
        const CGFloat t = h > 0 ? (x - a.x) / h : 0.0;
        if (spanOnFloor(a, b) && t > 0.0 && t < 1.0) continue;
        const CGFloat t2 = t * t, t3 = t2 * t;
        _samples[(size_t)s] = (float)((2 * t3 - 3 * t2 + 1) * a.y + (t3 - 2 * t2 + t) * h * tangent[i] +
                                      (3 * t2 - 2 * t3) * b.y + (t3 - t2) * h * tangent[i + 1]);
    }
    // The sample nearest to a knot takes its level, so a narrow peak that
    // falls between two samples keeps its height.
    const double span = _gpu->sampleFraction(count - 1) - _gpu->sampleFraction(0);
    if (span <= 0.0) return;
    for (const CGPoint &p : k) {
        const long s = std::lround((p.x - _gpu->sampleFraction(0)) / span * (count - 1));
        if (s >= 0 && s < count && _samples[(size_t)s] > SpectrumGpu::kNoLine) _samples[(size_t)s] = (float)p.y;
    }
}

// Append the smooth curve through the knots, assuming the path's current
// point is already at k[0].
- (void)appendSmoothCurve:(const std::vector<CGPoint> &)k
                   toPath:(NSBezierPath *)p
              liftAtFloor:(BOOL)liftAtFloor {
    const size_t n = k.size();
    if (n < 2) return;
    const std::vector<CGFloat> tangent = curveTangents(k);
    bool lifted = false;
    for (size_t i = 0; i + 1 < n; ++i) {
        if (liftAtFloor && spanOnFloor(k[i], k[i + 1])) { lifted = true; continue; }
        if (lifted) { [p moveToPoint:[self mapF:k[i].x mag:k[i].y]]; lifted = false; }
        const CGFloat h3 = (k[i + 1].x - k[i].x) / 3.0;
        [p curveToPoint:[self mapF:k[i + 1].x mag:k[i + 1].y]
          controlPoint1:[self mapF:k[i].x + h3 mag:k[i].y + tangent[i] * h3]
          controlPoint2:[self mapF:k[i + 1].x - h3 mag:k[i + 1].y - tangent[i + 1] * h3]];
    }
}

- (NSBezierPath *)areaPathForValues:(const std::vector<float> &)v {
    NSBezierPath *p = [NSBezierPath bezierPath];
    const std::vector<CGPoint> k = [self curveKnotsForValues:v];
    if (k.empty()) return p;
    [p moveToPoint:[self mapF:0.0 mag:0.0]];
    [p lineToPoint:[self mapF:k[0].x mag:k[0].y]];
    [self appendSmoothCurve:k toPath:p liftAtFloor:NO];
    [p lineToPoint:[self mapF:1.0 mag:0.0]];
    [p closePath];
    return p;
}

- (NSBezierPath *)linePathForValues:(const std::vector<float> &)v {
    NSBezierPath *p = [NSBezierPath bezierPath];
    const std::vector<CGPoint> k = [self curveKnotsForValues:v];
    if (k.empty()) return p;
    [p moveToPoint:[self mapF:k[0].x mag:k[0].y]];
    [self appendSmoothCurve:k toPath:p liftAtFloor:YES];
    return p;
}

#pragma mark - Grids

// dB guides: lines of constant magnitude across the frequency axis.
- (void)drawDbGuidesInContext:(CGContextRef)ctx {
    const double range = _rangeDb;
    const double floorDb = _topDb - range;
    if (range <= 0) return;

    NSDictionary *attrs = textAttrs(labelFont(kLabelWeight, _textSize), [self gridLabelColor]);
    CGContextSetLineWidth(ctx, 1.0);
    NSColor *lineColor = [self gridLineColor];
    // Labels go top line first; one that would overlap the previous label is
    // left out (its line stays), so short panels keep every other one.
    CGFloat lastLabelEdge = CGFLOAT_MAX;
    const CGFloat labelGap = 2.0;
    const auto clampStart = [](CGFloat start, CGFloat size, CGFloat length) {
        return std::max<CGFloat>(0.0, std::min<CGFloat>(start, length - size));
    };

    for (const auto &[db, label] : [self dbGuides]) {
        const CGFloat v = (db - floorDb) / range;
        // Per line: drawing a label sets the context's colors to its own.
        CGContextSetStrokeColorWithColor(ctx, lineColor.CGColor);
        const NSSize sz = [label sizeWithAttributes:attrs];

        if (_vertical) {
            const CGFloat x = std::round(_pOx + v * _pMag) + 0.5;
            CGContextBeginPath(ctx);
            CGContextMoveToPoint(ctx, x, _pOy);
            CGContextAddLineToPoint(ctx, x, _pOy + _pFreq);
            CGContextStrokePath(ctx);
            // Centred on the line, but kept whole at the view's edges. Lower
            // levels run to the left.
            const CGFloat lx = clampStart(x - sz.width / 2, sz.width, self.bounds.size.width);
            if (lx + sz.width + labelGap > lastLabelEdge) continue;
            lastLabelEdge = lx;
            [label drawAtPoint:NSMakePoint(lx, kMarginBottom + (_pOy - kMarginBottom - sz.height) / 2)
                withAttributes:attrs];
        } else {
            const CGFloat y = std::round(_pOy + v * _pMag) + 0.5;
            CGContextBeginPath(ctx);
            CGContextMoveToPoint(ctx, _pOx, y);
            CGContextAddLineToPoint(ctx, _pOx + _pFreq, y);
            CGContextStrokePath(ctx);
            // Centred on the line, but kept whole at the view's edges.
            const CGFloat ly = clampStart(y - sz.height / 2, sz.height, self.bounds.size.height);
            if (ly + sz.height + labelGap > lastLabelEdge) continue;
            lastLabelEdge = ly;
            [label drawAtPoint:NSMakePoint(_pOx + _pFreq + kDbLabelGap, ly) withAttributes:attrs];
        }
    }
}

// Frequency axis: lines of constant frequency across the magnitude axis.
- (void)drawFreqAxisInContext:(CGContextRef)ctx {
    NSDictionary *attrs = textAttrs(labelFont(kLabelWeight, _textSize), [self gridLabelColor]);
    NSDictionary *decadeAttrs = textAttrs(labelFont(kDecadeLabelWeight, _textSize), [self decadeLabelColor]);
    CGContextSetLineWidth(ctx, 1.0);
    NSColor *full = [self gridLineColor];
    NSColor *major = [full colorWithAlphaComponent:full.alphaComponent * kDecadeGridAlpha];
    NSColor *minor = [full colorWithAlphaComponent:full.alphaComponent * kMinorGridAlpha];

    const std::vector<double> ticks = [self freqAxisTicks];
    if (ticks.empty()) return;

    for (double f : ticks) {
        const CGFloat a = std::round(_pFreq * [self fractionForHz:f]) + 0.5;
        // Decades (100 Hz, 1 kHz, 10 kHz) stand out; the lines between are fainter.
        const double mantissa = f / std::pow(10.0, std::floor(std::log10(f) + 1e-9));
        const bool isMajor = _freqScale == FreqScaleLinear || std::fabs(mantissa - 1.0) < 1e-6;
        CGContextSetStrokeColorWithColor(ctx, (isMajor ? major : minor).CGColor);
        CGContextBeginPath(ctx);
        if (_vertical) {
            CGContextMoveToPoint(ctx, _pOx, _pOy + a);
            CGContextAddLineToPoint(ctx, _pOx + _pMag, _pOy + a);
        } else {
            CGContextMoveToPoint(ctx, _pOx + a, _pOy);
            CGContextAddLineToPoint(ctx, _pOx + a, _pOy + _pMag);
        }
        CGContextStrokePath(ctx);
    }

    // Labels are centred on their line but clamped inside the plot, so the
    // range ends stay labelled. On log scales decades go first, then 2x and
    // 5x, then 3x, 4x, 6x and 8x (20 30 40 50 60 80 100 200 ... 20k); a label
    // that would come too close to one already placed is left out, so narrow
    // panels and the squeezed bass of the soft-log scale keep only the first tiers.
    struct Placed { NSString *label; NSSize size; CGFloat start, ext; bool decade; };
    const auto mantissaOf = [](double f) { return f / std::pow(10.0, std::floor(std::log10(f) + 1e-9)); };
    auto place = [&](double f) -> Placed {
        NSString *label = (f >= 1000.0)
            ? [NSString stringWithFormat:@"%gk", f / 1000.0]
            : [NSString stringWithFormat:@"%g", f];
        const bool decade = _freqScale != FreqScaleLinear && std::fabs(mantissaOf(f) - 1.0) < 1e-6;
        const NSSize sz = [label sizeWithAttributes:decade ? decadeAttrs : attrs];
        const CGFloat ext = _vertical ? sz.height : sz.width;
        CGFloat s = _pFreq * [self fractionForHz:f] - ext / 2;
        s = std::max<CGFloat>(0.0, std::min<CGFloat>(s, _pFreq - ext));
        return {label, sz, s, ext, decade};
    };
    auto draw = [&](const Placed &p) {
        NSPoint at = _vertical ? NSMakePoint(_pOx + _pMag + 5, _pOy + p.start)
                               : NSMakePoint(_pOx + p.start, kMarginBottom + (_pOy - kMarginBottom - p.size.height) / 2 + 1);
        [p.label drawAtPoint:at withAttributes:p.decade ? decadeAttrs : attrs];
    };

    const CGFloat pad = _vertical ? 6.0 : 14.0;
    const auto rank = [&](size_t i) {
        if (_freqScale == FreqScaleLinear) return 1;
        const double m = mantissaOf(ticks[i]);
        if (std::fabs(m - 1.0) < 1e-6) return 1;
        if (std::fabs(m - 2.0) < 1e-6 || std::fabs(m - 5.0) < 1e-6) return 2;
        for (double k : {3.0, 4.0, 6.0, 8.0})
            if (std::fabs(m - k) < 1e-6) return 3;
        return 4;   // gridline only
    };
    std::vector<Placed> placed;
    for (int tier = 1; tier <= 3; ++tier) {
        for (size_t i = 0; i < ticks.size(); ++i) {
            if (rank(i) != tier) continue;
            const Placed p = place(ticks[i]);
            const bool clear = std::none_of(placed.begin(), placed.end(), [&](const Placed &q) {
                return p.start < q.start + q.ext + pad && q.start < p.start + p.ext + pad;
            });
            if (clear) placed.push_back(p);
        }
    }
    for (const Placed &p : placed) draw(p);
}

// Gridline frequencies, ascending. Log scales use 1..9 x 10^e, adding 1.5x
// (and 1.25x/1.75x) when that decade's 1x..2x span is wide enough, so the top
// octave (10k-20k) is not left empty. Linear scale uses a round step ~50px apart.
- (std::vector<double>)freqAxisTicks {
    std::vector<double> ticks;
    if (_pFreq <= 1.0) return ticks;

    if (_freqScale != FreqScaleLinear) {
        for (int e = 1; e <= 5; ++e) {
            const double decade = std::pow(10.0, e);
            // Per decade: the soft-log scale squeezes the low ones.
            const CGFloat oneToTwo = _pFreq * ([self fractionForHz:2.0 * decade] -
                                               [self fractionForHz:decade]);
            std::vector<double> mant = {1, 2, 3, 4, 5, 6, 7, 8, 9};
            if (oneToTwo >= 48.0)  mant.push_back(1.5);
            if (oneToTwo >= 120.0) { mant.push_back(1.25); mant.push_back(1.75); }
            std::sort(mant.begin(), mant.end());

            for (double m : mant) {
                const double f = m * decade;
                if (f < _minHz) continue;
                if (f > _maxHz) break;
                ticks.push_back(f);
            }
        }
    } else {
        const double target = (_maxHz - _minHz) * 50.0 / _pFreq;  // Hz per ~50px
        const double p = std::pow(10.0, std::floor(std::log10(target)));
        double step = 10.0 * p;
        for (double m : {1.0, 2.0, 5.0}) {
            if (m * p >= target) { step = m * p; break; }
        }
        for (double f = std::ceil(_minHz / step) * step; f <= _maxHz + 0.5; f += step) {
            ticks.push_back(f);
        }
    }
    return ticks;
}

#pragma mark - Bar labels

// Compact 3-significant-digit frequency in the style of hardware analyzers:
// 21.5, 147, 1k14, 12k5, 20k.
static NSString *compactHz(double f) {
    if (f <= 0) return @"0";
    const int digits = (int)std::floor(std::log10(f)) + 1;
    const double scale = std::pow(10.0, 3 - digits);
    f = std::round(f * scale) / scale;

    const bool kilo = f >= 1000.0;
    const double v = kilo ? f / 1000.0 : f;
    const int intDigits = v >= 100 ? 3 : (v >= 10 ? 2 : 1);
    NSString *s = [NSString stringWithFormat:@"%.*f", std::max(0, 3 - intDigits), v];
    if ([s containsString:@"."]) {
        while ([s hasSuffix:@"0"]) s = [s substringToIndex:s.length - 1];
        if ([s hasSuffix:@"."]) s = [s substringToIndex:s.length - 1];
    }
    if (!kilo) return s;
    return [s containsString:@"."] ? [s stringByReplacingOccurrencesOfString:@"." withString:@"k"]
                                   : [s stringByAppendingString:@"k"];
}

- (NSDictionary *)barLabelAttrs {
    return textAttrs([NSFont systemFontOfSize:_textSize - 1 weight:kLabelWeight], [self gridLabelColor]);
}

// Label text matches the analyzer's band centres: geometric mean of the band
// edges on a log scale (fraction (i + 0.5) / n), arithmetic mean on linear.
- (void)ensureBarLabelsForCount:(NSInteger)n {
    if (_barLabels && (NSInteger)_barLabels.count == n) return;
    NSDictionary *attrs = [self barLabelAttrs];
    NSMutableArray<NSString *> *labels = [NSMutableArray arrayWithCapacity:n];
    CGFloat maxW = 0, h = 0;
    for (NSInteger i = 0; i < n; ++i) {
        const NSInteger iso = _thirdOctaveFirst + i;
        NSString *s = _thirdOctaveFirst >= 0 && iso < kThirdOctaveCount
                          ? @(kThirdOctaveNames[iso])
                          : compactHz([self hzForFraction:((CGFloat)i + 0.5) / n]);
        NSSize sz = [s sizeWithAttributes:attrs];
        maxW = MAX(maxW, sz.width);
        h = MAX(h, sz.height);
        [labels addObject:s];
    }
    _barLabels = labels;
    _barLabelMaxW = std::ceil(maxW);
    _barLabelH = std::ceil(h);
}

// One lane when every bar fits a label; otherwise two staggered lanes and,
// if still too dense, a label every Nth bar.
- (void)layoutBarLabelsForCount:(NSInteger)n length:(CGFloat)len crossSpace:(CGFloat)cross {
    [self ensureBarLabelsForCount:n];
    const CGFloat slot = len / (CGFloat)n;
    const CGFloat need = (_vertical ? _barLabelH : _barLabelMaxW + 3.0) + 1.0;
    const BOOL roomForTwo = cross >= (_vertical ? 160.0 : 90.0);

    _blLaneSize = _vertical ? _barLabelMaxW + 4.0 : _barLabelH;
    if (slot >= need || !roomForTwo) {
        _blLanes = 1;
        _blStride = (NSInteger)std::ceil(need / slot);
    } else {
        _blLanes = 2;
        _blStride = (NSInteger)std::ceil(need / (2.0 * slot));
    }
    if (_blStride < 1) _blStride = 1;
}

- (void)drawBarLabelsCount:(NSInteger)n {
    if ((NSInteger)_barLabels.count != n) return;
    NSDictionary *attrs = [self barLabelAttrs];
    const CGFloat slot = _pFreq / (CGFloat)n;
    CGFloat laneEnd[2] = {-1000.0, -1000.0};

    for (NSInteger i = 0, k = 0; i < n; i += _blStride, ++k) {
        NSString *label = _barLabels[i];
        NSSize sz = [label sizeWithAttributes:attrs];
        const CGFloat ext = _vertical ? sz.height : sz.width;
        const NSInteger lane = _blLanes > 1 ? (k % 2) : 0;

        // Centre on the bar, clamp inside the plot, skip on collision.
        CGFloat s = ((CGFloat)i + 0.5) * slot - ext / 2;
        s = std::max<CGFloat>(0.0, std::min<CGFloat>(s, _pFreq - ext));
        if (s < laneEnd[lane] + 1.0) continue;
        laneEnd[lane] = s + ext;

        NSPoint p;
        if (_vertical) {
            p = NSMakePoint(_pOx + _pMag + 4.0 + lane * _blLaneSize, _pOy + s);
        } else {
            p = NSMakePoint(_pOx + s, _pOy - 1.0 - (lane + 1) * _blLaneSize);
        }
        [label drawAtPoint:p withAttributes:attrs];
    }
}

#pragma mark - Readout

// Exact frequency for the readout; finer than the axis labels.
static NSString *readoutHz(double f) {
    if (f >= 10000.0) return [NSString stringWithFormat:@"%.1f kHz", f / 1000.0];
    if (f >= 1000.0)  return [NSString stringWithFormat:@"%.2f kHz", f / 1000.0];
    return [NSString stringWithFormat:@"%.0f Hz", f];
}

// Nearest equal-tempered note (A4 = 440 Hz) and the offset from it in cents.
static NSString *noteName(double f) {
    if (f <= 0) return @"";
    const kathos::pitch::NearestNote n = kathos::pitch::nearestNote(f);
    return [NSString stringWithFormat:@"%s %+ld\u00A2", kathos::pitch::noteNameText(n.note).c_str(),
                                      std::lround(n.cents)];
}

// The live level (0..1) at frequency fraction t, between the curve's knots.
- (CGFloat)levelAtFraction:(CGFloat)t {
    const NSInteger n = (NSInteger)_bars.size();
    if (n <= 0) return 0;
    const CGFloat x = t * n - 0.5;
    const NSInteger i0 = std::clamp<NSInteger>((NSInteger)std::floor(x), 0, n - 1);
    const NSInteger i1 = std::min<NSInteger>(i0 + 1, n - 1);
    const CGFloat u = std::clamp<CGFloat>(x - (CGFloat)i0, 0.0, 1.0);
    const CGFloat v = _bars[(size_t)i0] * (1.0 - u) + _bars[(size_t)i1] * u;
    return std::clamp<CGFloat>(v, 0.0, 1.0);
}

// The readout's level hold: how long a level stays, and how fast it then falls.
static constexpr double kReadoutHoldSeconds = 0.5;
static constexpr double kReadoutFallDbPerSec = 12.0;

// The level the readout shows for live level `live` at fraction `t`: held,
// then falling, and taken afresh when the mouse moves to another frequency.
- (CGFloat)heldReadoutLevel:(CGFloat)live at:(CGFloat)t {
    const double now = CACurrentMediaTime();
    const CGFloat pixel = 1.0 / std::max<CGFloat>(_pFreq, 1.0);
    if (!_readoutHeld || std::fabs(t - _readoutT) > pixel * 0.5) {
        _readoutHeld = YES;
        _readoutT = t;
        _readoutLevel = live;
        _readoutPeakTime = now;
    } else if (live >= _readoutLevel) {
        _readoutLevel = live;
        _readoutPeakTime = now;
    } else if (now - _readoutPeakTime > kReadoutHoldSeconds) {
        const double dt = std::clamp(now - _readoutDrawn, 0.0, 0.1);
        const CGFloat fall = static_cast<CGFloat>(kReadoutFallDbPerSec * dt / std::max<double>(_rangeDb, 1.0));
        _readoutLevel = std::max(live, _readoutLevel - fall);
    }
    _readoutDrawn = now;
    return _readoutLevel;
}

// Forget the held level and the box width (the mouse came or went).
- (void)resetReadout {
    _readoutHeld = NO;
    _readoutWidth = 0;
}

// Under the mouse: dashed crosshair through the live curve, a dot on it, a
// box with frequency, note and level, and the frequency on the axis. The
// crosshair and the dot follow the curve; the box sits by the mouse and its
// level is held (heldReadoutLevel), so it can be read while the music moves.
- (void)drawReadoutInContext:(CGContextRef)ctx {
    if (_pFreq <= 1.0 || _pMag <= 1.0) return;
    const CGFloat along = _vertical ? _hoverPoint.y - _pOy : _hoverPoint.x - _pOx;
    const CGFloat across = _vertical ? _hoverPoint.x - _pOx : _hoverPoint.y - _pOy;
    if (along < 0 || along > _pFreq || across < 0 || across > _pMag) return;   // over the labels
    CGFloat t = along / _pFreq;
    CGFloat m;
    if (_drawMode == DrawModeBars) {
        // The bar under the mouse: its level, at its centre frequency.
        const NSInteger n = (NSInteger)_bars.size();
        const NSInteger i = std::clamp<NSInteger>((NSInteger)(t * n), 0, n - 1);
        t = ((CGFloat)i + 0.5) / (CGFloat)n;
        m = std::clamp<CGFloat>(_bars[(size_t)i], 0.0, 1.0);
    } else {
        m = [self levelAtFraction:t];
    }
    const CGFloat held = [self heldReadoutLevel:m at:t];
    const double hz = [self hzForFraction:t];
    // The true level: the drawing is tilted by the slope around 1 kHz (a
    // viewing aid), the number is not. Bars were tilted at their centre
    // frequency, which is `hz` for a bar.
    const double tilt = hz > 0.0 ? _slopeDbPerOct * std::log2(hz / 1000.0) : 0.0;
    const double db = (_topDb - _rangeDb) + held * _rangeDb - tilt;

    NSColor *base = [self barColor];
    NSColor *ink = [self inkColor];
    NSColor *bg = [self bgColor];

    // Crosshair, pixel aligned.
    const CGFloat dash[] = {3.0, 3.0};
    CGContextSaveGState(ctx);
    CGContextSetLineWidth(ctx, 1.0);
    CGContextSetLineDash(ctx, 0, dash, 2);
    CGContextSetStrokeColorWithColor(ctx, [ink colorWithAlphaComponent:0.35].CGColor);
    CGPoint a = [self mapF:t mag:0.0], b = [self mapF:t mag:1.0];
    CGPoint c = [self mapF:0.0 mag:m], d = [self mapF:1.0 mag:m];
    if (_vertical) { a.y = b.y = std::round(a.y) + 0.5; c.x = d.x = std::round(c.x) + 0.5; }
    else           { a.x = b.x = std::round(a.x) + 0.5; c.y = d.y = std::round(c.y) + 0.5; }
    CGContextBeginPath(ctx);
    CGContextMoveToPoint(ctx, a.x, a.y);
    CGContextAddLineToPoint(ctx, b.x, b.y);
    CGContextMoveToPoint(ctx, c.x, c.y);
    CGContextAddLineToPoint(ctx, d.x, d.y);
    CGContextStrokePath(ctx);
    CGContextRestoreGState(ctx);

    // The point on the live curve.
    const CGPoint p = [self mapF:t mag:m];
    NSBezierPath *dot = [NSBezierPath bezierPathWithOvalInRect:NSMakeRect(p.x - 4.0, p.y - 4.0, 8.0, 8.0)];
    [bg setFill];
    [dot fill];
    dot.lineWidth = kLiveLineWidth;
    [base setStroke];
    [dot stroke];

    // Box: "702 Hz  F5 +9¢  -21.6 dB", the note in the theme colour.
    NSFont *font = labelFont(NSFontWeightMedium, _textSize);
    NSDictionary *inkAttrs = textAttrs(font, ink);
    NSDictionary *noteAttrs = textAttrs(font, base);
    NSMutableAttributedString *text = [[NSMutableAttributedString alloc]
        initWithString:[readoutHz(hz) stringByAppendingString:@"   "] attributes:inkAttrs];
    [text appendAttributedString:[[NSAttributedString alloc]
        initWithString:[noteName(hz) stringByAppendingString:@"   "] attributes:noteAttrs]];
    NSString *level = held <= 0.0 ? [NSString stringWithFormat:@"< %.0f dB", _topDb - _rangeDb - tilt]
                               : [NSString stringWithFormat:@"%.1f dB", db];
    [text appendAttributedString:[[NSAttributedString alloc] initWithString:level attributes:inkAttrs]];

    const NSSize sz = text.size;
    const CGFloat padX = 10.0, padY = 6.0, off = 14.0;
    _readoutWidth = std::max(_readoutWidth, std::ceil(sz.width) + 2 * padX);
    const CGFloat bw = _readoutWidth, bh = std::ceil(sz.height) + 2 * padY;
    const CGRect plot = _vertical ? CGRectMake(_pOx, _pOy, _pMag, _pFreq) : CGRectMake(_pOx, _pOy, _pFreq, _pMag);
    // By the mouse, not by the curve: it stays where you look.
    const NSPoint mouse = _hoverPoint;
    CGFloat x = mouse.x + off, y = mouse.y + off;
    if (x + bw > CGRectGetMaxX(plot)) x = mouse.x - off - bw;
    if (y + bh > CGRectGetMaxY(plot)) y = mouse.y - off - bh;
    x = std::clamp<CGFloat>(x, CGRectGetMinX(plot), std::max(CGRectGetMinX(plot), CGRectGetMaxX(plot) - bw));
    y = std::clamp<CGFloat>(y, CGRectGetMinY(plot), std::max(CGRectGetMinY(plot), CGRectGetMaxY(plot) - bh));
    NSBezierPath *box = [NSBezierPath bezierPathWithRoundedRect:NSMakeRect(x, y, bw, bh) xRadius:6 yRadius:6];
    [[bg colorWithAlphaComponent:0.92] setFill];
    [box fill];
    box.lineWidth = 1.0;
    [[ink colorWithAlphaComponent:0.18] setStroke];
    [box stroke];
    [text drawAtPoint:NSMakePoint(x + padX, y + padY)];

    // The frequency on the axis, over the labels there.
    if (!_freqAxisDrawn || _drawMode != DrawModeCurve) return;
    NSString *tag = hz >= 1000.0 ? [NSString stringWithFormat:@"%.2fk", hz / 1000.0]
                                 : [NSString stringWithFormat:@"%.0f", hz];
    NSDictionary *tagAttrs = textAttrs(labelFont(NSFontWeightSemibold, _textSize), bg);
    const NSSize ts = [tag sizeWithAttributes:tagAttrs];
    const CGFloat tw = std::ceil(ts.width) + 10.0, th = std::ceil(ts.height) + 2.0;
    CGRect pill;
    if (_vertical) {
        // Kept inside the view: the label column can be narrower than the tag.
        const CGFloat px = std::min<CGFloat>(_pOx + _pMag + 3.0, self.bounds.size.width - tw);
        pill = CGRectMake(px, std::round(a.y - th / 2.0), tw, th);
    } else {
        // std::clamp would be undefined when the plot is narrower than the tag.
        const CGFloat px = std::max<CGFloat>(_pOx, std::min<CGFloat>(std::round(a.x - tw / 2.0), _pOx + _pFreq - tw));
        pill = CGRectMake(px, kMarginBottom + (_pOy - kMarginBottom - th) / 2.0 + 1.0, tw, th);
    }
    NSBezierPath *pillPath = [NSBezierPath bezierPathWithRoundedRect:pill xRadius:4 yRadius:4];
    [[ink colorWithAlphaComponent:0.9] setFill];
    [pillPath fill];
    [tag drawAtPoint:NSMakePoint(pill.origin.x + 5.0, pill.origin.y + 1.0) withAttributes:tagAttrs];
}

- (void)drawPlaceholder:(CGRect)bounds {
    NSString *msg = @"Kathos Analyzer";
    NSDictionary *attrs = textAttrs([NSFont systemFontOfSize:11], [NSColor tertiaryLabelColor]);
    NSSize sz = [msg sizeWithAttributes:attrs];
    NSPoint p = NSMakePoint((bounds.size.width - sz.width) / 2,
                            (bounds.size.height - sz.height) / 2);
    [msg drawAtPoint:p withAttributes:attrs];
}

- (void)viewDidMoveToWindow {
    [super viewDidMoveToWindow];
    _hovering = NO;   // no mouseExited: when the view changes windows
    [self resetReadout];
    [self hoverChanged];
}

- (void)viewDidHide {
    [super viewDidHide];
    _hovering = NO;   // nor when it is hidden
    [self resetReadout];
    [self hoverChanged];
}

#pragma mark - Appearance changes

- (void)viewDidChangeEffectiveAppearance {
    [super viewDidChangeEffectiveAppearance];
    [self setNeedsDisplay:YES];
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
    if (_hovering && self.window) {
        const NSPoint p = [self convertPoint:self.window.mouseLocationOutsideOfEventStream fromView:nil];
        if (!NSPointInRect(p, self.bounds)) {
            _hovering = NO;
            [self hoverChanged];
        }
    }
}

- (void)mouseEntered:(NSEvent *)event {
    _hovering = YES;
    [self resetReadout];
    _hoverPoint = [self convertPoint:event.locationInWindow fromView:nil];
    [self hoverChanged];
    [super mouseEntered:event];
}

- (void)mouseMoved:(NSEvent *)event {
    _hovering = YES;
    _hoverPoint = [self convertPoint:event.locationInWindow fromView:nil];
    [self hoverChanged];
    [super mouseMoved:event];
}

- (void)mouseExited:(NSEvent *)event {
    _hovering = NO;
    [self resetReadout];
    [self hoverChanged];
    [super mouseExited:event];
}

@end
