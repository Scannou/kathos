//
//  SpectrogramView.mm
//  kathos-render (ported from foo_jl_spectrogram_mac SpectrogramView.mm)
//

#include "kathos/render/SpectrogramView.h"

#import "kathos/render/AnimatedView.h"
#import "kathos/render/ThemeColor.h"
#import "kathos/render/TilesView.h"

#include "kathos/render/SpectrogramPicture.h"
#include "kathos/render/SpectrogramStrip.h"

#import <QuartzCore/QuartzCore.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>

using namespace kathos::spectrogram;

namespace {
    // A new plot size along the frequency axis is adopted once it has held this long. Until then the
    // existing tiles stretch, instead of a new tile per resize step.
    const CFTimeInterval kResizeSettle = 0.25;
    // About a quarter of an hour at the default speed on a Retina screen.
    constexpr double kMostSincePlaced = 200000.0;
}

// The columns move across the plot as Core Animation tile layers. A time-axis
// source while it scrolls sideways towards the right (vertical orientation, not
// reversed): a Kathos Tuner history can line up with it.
@interface KathosSpectrogramView : KathosAnimatedView <KathosTimeAxisSource>
- (void)applySettings:(const SpectrogramSettings &)settings;
- (void)setTopDb:(double)topDb;
// See SpectrogramView::setDelay().
@property (nonatomic) double delay;
- (NSInteger)plotRows;
- (CGFloat)columnsPerPoint;
- (CGFloat)plotInsetRight;
- (void)appendColumn:(const float *)levels rows:(NSInteger)rows line:(const kathos::BeatLines::Line &)line;
- (void)flushWithPhase:(CGFloat)phase;
@end

@implementation KathosSpectrogramView {
    KathosTilesView *_plotView;   // of _strip's tiles, in the same order
    KathosTilesOverlayView *_overlayView;

    SpectrogramPicture _picture;
    SpectrogramStrip _strip;
    kathos::ui::BarNumbers _numbers;   // of the bars, as _plotView has them
    int      _linePixels;           // columns the last line still covers
    double   _lineShare;
    CGFloat  _phase;                // sub-column shift of the picture, 0..1
    double   _placedAt;             // columns and phase when all the tiles were placed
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

        _plotView = [[KathosTilesView alloc] initWithFrame:self.bounds];
        [self addSubview:_plotView];

        _overlayView = [[KathosTilesOverlayView alloc] initWithFrame:self.bounds flipped:NO];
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
    [_plotView setFill:silence];
    CGColorRelease(silence);
    [self setNeedsDisplay:YES];

    [self layoutPlot];
    [self rebuildNumbers];
}

- (BOOL)wantsUpdateLayer { return YES; }

- (void)updateLayer {
    self.layer.backgroundColor = kathos::ui::nsColor(_picture.background()).CGColor;
}

- (void)viewDidChangeEffectiveAppearance {
    [super viewDidChangeEffectiveAppearance];
    _picture.setAppearance([self isDarkAppearance]);
    [self rebuildNumbers];
    [self setNeedsDisplay:YES];
    [_overlayView setNeedsDisplay:YES];
}

- (void)viewDidHide {
    [super viewDidHide];
    _picture.setProbe(std::nullopt);   // no mouseUp: when the view is hidden
}

// Tiles are filled from the LUT matched once to the window's colour space and
// tagged with it.
- (void)rebuildTileLut {
    const uint32_t *lut = _picture.lut();
    std::copy(lut, lut + kLutSize, _tileLut);
    if (_tileColorSpace) CGColorSpaceRelease(_tileColorSpace);
    _tileColorSpace = kathos::ui::createMatchedColours(_tileLut, kLutSize, _colorSpace, self.window);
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
- (double)timeAxisDelay { return _delay; }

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

- (void)appendColumn:(const float *)levels rows:(NSInteger)rows line:(const kathos::BeatLines::Line &)line {
    if (line.kind != kathos::BeatLines::Line::None) {
        // A point wide.
        _linePixels = std::max(1, (int)std::lround([self columnsPerPoint]));
        _lineShare = kathos::ui::lineShare(line.kind);
    }
    const double share = _linePixels > 0 ? _lineShare : 0.0;
    if (_linePixels > 0) --_linePixels;
    if (_strip.append(levels, (int)rows, _tileLut, _picture.songInk(), share)) [_plotView addTile];
    if (!line.numbered) return;
    _numbers.add(_strip.columns() - 1, line.bar);
    [self addNumber:_numbers.all().back()];
}

- (void)addNumber:(const kathos::ui::BarNumbers::Number &)number {
    [CATransaction begin];
    [CATransaction setDisableActions:YES];
    [_plotView addNumber:number.text font:_picture.numberFont() ink:_picture.numberColour() background:_picture.numberBackground() scale:[self columnsPerPoint]];
    [self placeNumber:_plotView.numberCount - 1];
    [CATransaction commit];
}

// Right of its line at the top, or above it at the left where time runs up.
- (void)placeNumber:(size_t)index {
    using kathos::ui::kBarNumberGap;
    SpectrogramStrip::Tile line;
    line.start = _numbers.all()[index].column;
    line.count = 1;
    const CGFloat along = _strip.place(line, [self timeColumns], _phase, _picture.settings().reverseScroll).from / [self columnsPerPoint];
    const CGPoint at = _picture.horizontal()
        ? CGPointMake(kBarNumberGap, along + kBarNumberGap)
        : CGPointMake(along + kBarNumberGap, _picture.plot().h - kBarNumberGap - [_plotView numberSize:index].height);
    const CGPoint shift = _plotView.shift;
    [_plotView placeNumber:index at:CGPointMake(at.x - shift.x, at.y - shift.y)];
}

// In other colours or another size.
- (void)rebuildNumbers {
    [_plotView dropNumbers:_plotView.numberCount];
    for (const auto &number : _numbers.all()) [self addNumber:number];
}

- (void)dropPassedNumbers {
    [_plotView dropNumbers:_numbers.dropBefore(_strip.columns() - [self timeColumns] - (int64_t)(40.0 * [self columnsPerPoint]))];
}

// Hand the tile's filled columns to its layer as an image.
- (void)uploadTile:(size_t)index {
    const SpectrogramStrip::Tile &tile = _strip.tiles()[index];
    const bool horizontal = _picture.horizontal();
    const size_t n = (size_t)tile.count, rows = (size_t)tile.rows;
    uint32_t *image = (uint32_t *)std::malloc(n * rows * sizeof(uint32_t));
    if (!image) return;
    _strip.takeImage(index, horizontal, _picture.settings().reverseScroll, image);
    [_plotView setTile:index pixels:image width:horizontal ? rows : n height:horizontal ? n : rows space:_tileColorSpace];
}

- (void)flushWithPhase:(CGFloat)phase {
    _phase = phase;
    [CATransaction begin];
    [CATransaction setDisableActions:YES];
    // Now and then all of them, so that the places stay small numbers.
    if ([self passedSincePlaced] > kMostSincePlaced) [self positionTiles];
    [_plotView dropTiles:_strip.dropPassed([self timeColumns])];
    [self dropPassedNumbers];
    // The tiles move together; one with new columns is placed for its new length.
    const CGFloat moved = (_picture.settings().reverseScroll ? 1.0 : -1.0) * [self passedSincePlaced] / [self columnsPerPoint];
    _plotView.shift = _picture.horizontal() ? CGPointMake(0.0, moved) : CGPointMake(moved, 0.0);
    for (size_t i = 0; i < _strip.tiles().size(); ++i) {
        if (!_strip.tiles()[i].changed) continue;
        [self uploadTile:i];
        [self placeTile:i];
    }
    [CATransaction commit];
}

// The plot along the time axis.
- (int64_t)timeColumns { return std::llround(_picture.timeLength() * [self columnsPerPoint]); }

// How far the picture has moved since positionTiles, in columns.
- (double)passedSincePlaced { return static_cast<double>(_strip.columns()) + _phase - _placedAt; }

- (void)placeTile:(size_t)index {
    const CGFloat scale = [self columnsPerPoint];
    const SpectrogramStrip::Place at =
        _strip.place(_strip.tiles()[index], [self timeColumns], _phase, _picture.settings().reverseScroll);
    const kathos::ui::Rect &plot = _picture.plot();
    const CGRect frame = _picture.horizontal() ? CGRectMake(0.0, at.from / scale, plot.w, at.length / scale)
                                               : CGRectMake(at.from / scale, 0.0, at.length / scale, plot.h);
    const CGPoint shift = _plotView.shift;
    [_plotView placeTile:index at:CGRectOffset(frame, -shift.x, -shift.y)];
}

// Place all of them, for a new size or scale.
- (void)positionTiles {
    [_plotView dropTiles:_strip.dropPassed([self timeColumns])];
    _plotView.shift = CGPointZero;
    _placedAt = static_cast<double>(_strip.columns()) + _phase;
    for (size_t i = 0; i < _plotView.tileCount; ++i) [self placeTile:i];
    for (size_t i = 0; i < _plotView.numberCount; ++i) [self placeNumber:i];
}

- (void)clear {
    [_plotView clearTiles];
    [_plotView dropNumbers:_plotView.numberCount];
    _numbers.clear();
    _linePixels = 0;
    _strip.clear();
    _phase = 0.0;
    [self positionTiles];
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
void SpectrogramView::setDelay(double seconds) { _native->view.delay = seconds; }
int SpectrogramView::plotRows() { return static_cast<int>([_native->view plotRows]); }
double SpectrogramView::columnsPerPoint() const { return [_native->view columnsPerPoint]; }
double SpectrogramView::plotInsetRight() const { return [_native->view plotInsetRight]; }
void SpectrogramView::appendColumn(const float* levels, int rows, const BeatLines::Line& line) {
    [_native->view appendColumn:levels rows:rows line:line];
}
void SpectrogramView::flush(double phase) { [_native->view flushWithPhase:phase]; }
void* SpectrogramView::native() const { return (__bridge void*)_native->view; }

} // namespace kathos::spectrogram
