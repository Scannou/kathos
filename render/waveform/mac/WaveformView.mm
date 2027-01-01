//
//  WaveformView.mm
//  kathos-render
//

#include "kathos/render/WaveformView.h"

#import "kathos/render/AnimatedView.h"
#import "kathos/render/ThemeColor.h"
#import "kathos/render/TilesView.h"

#include "kathos/render/BarMarks.h"
#include "kathos/render/WaveformPicture.h"
#include "kathos/render/WaveformStrip.h"

#import <QuartzCore/QuartzCore.h>

#include <cstdlib>
#include <cstring>
#include <vector>

using namespace kathos::waveform;

namespace {
    // About a quarter of an hour at the default speed on a Retina screen.
    constexpr int64_t kMostFromOrigin = 200000;
}

@interface KathosWaveformView : KathosAnimatedView
- (void)applySettings:(const WaveformSettings &)settings;
- (void)setTopDb:(double)topDb;
- (void)setSong:(BOOL)plays;
- (void)lineUp;
- (const WaveformPicture &)picture;
- (CGFloat)pixelsPerPoint;
- (void)append:(const Column &)column;
- (void)flushWithPhase:(double)phase;
@end

@implementation KathosWaveformView {
    KathosTilesView *_plotView;   // of _strip's tiles, in the same order
    KathosTilesOverlayView *_overlayView;

    WaveformPicture _picture;
    WaveformStrip _strip;
    kathos::ui::BarNumbers _numbers;   // of the bars, as _plotView has them
    double _phase;   // sub-column shift of the picture, 0..1
    int64_t _origin;                // the column at the tiles' own x = 0
    std::vector<uint32_t> _pixels;  // of the newest tile
    std::optional<kathos::ui::TimeAxis> _axis;   // as last laid out for
    WaveformPicture::Ink _ink;    // the colours matched to _inkSpace
    CGColorSpaceRef _inkSpace;    // the window's, or Display P3 without a window
}

- (instancetype)initWithFrame:(NSRect)frameRect {
    self = [super initWithFrame:frameRect];
    if (self) {
        self.wantsLayer = YES;
        _plotView = [[KathosTilesView alloc] initWithFrame:self.bounds];
        [self addSubview:_plotView];

        _overlayView = [[KathosTilesOverlayView alloc] initWithFrame:self.bounds flipped:YES];
        __weak KathosWaveformView *weakSelf = self;
        _overlayView.drawHandler = ^{ [weakSelf drawOverlay]; };
        [self addSubview:_overlayView];

        _picture.rightInset = [weakSelf](double natural) {
            KathosWaveformView *view = weakSelf;
            return view ? [view rightInsetForNatural:natural] : natural;
        };
        _picture.setAppearance([self isDarkAppearance]);
        [self applySettings:WaveformSettings{}];
    }
    return self;
}

- (void)dealloc {
    if (_inkSpace) CGColorSpaceRelease(_inkSpace);
}

- (BOOL)isFlipped { return YES; }

- (const WaveformPicture &)picture { return _picture; }

- (void)applySettings:(const WaveformSettings &)settings {
    const int channels = _picture.settings().channels;
    const double speed = _picture.pointsPerSecond();
    _picture.applySettings(settings);
    [self rebuildInk];
    [self layoutPlot];
    // What is there shows other signals, or another time per column.
    if (_picture.settings().channels != channels || _picture.pointsPerSecond() != speed) [self clear];
}

// The colours, matched to the window's colour space, for the tiles.
- (void)rebuildInk {
    _ink = _picture.ink();
    if (_inkSpace) CGColorSpaceRelease(_inkSpace);
    CGColorSpaceRef p3 = kathos::ui::createThemeColorSpace();
    _inkSpace = kathos::ui::createMatchedColours(_ink.data(), _ink.size(), p3, self.window);
    CGColorSpaceRelease(p3);
    _strip.redraw();
    [self rebuildNumbers];
    [_plotView setFill:kathos::ui::nsColor(_picture.background()).CGColor];
    [self setNeedsDisplay:YES];
    [_overlayView setNeedsDisplay:YES];
}

- (BOOL)wantsUpdateLayer { return YES; }

- (void)updateLayer {
    self.layer.backgroundColor = kathos::ui::nsColor(_picture.background()).CGColor;
}

- (void)viewDidChangeEffectiveAppearance {
    [super viewDidChangeEffectiveAppearance];
    _picture.setAppearance([self isDarkAppearance]);
    [self rebuildInk];
    [self showTiles];
}

- (void)viewDidHide {
    [super viewDidHide];
    _picture.setProbe(std::nullopt);   // no mouseUp: when the view is hidden
}

#pragma mark - Layout

- (CGFloat)pixelsPerPoint {
    const CGFloat scale = [self convertSizeToBacking:NSMakeSize(1.0, 1.0)].width;
    return scale > 0.0 ? scale : 1.0;
}

- (void)layoutPlot {
    const int rows = _picture.rows();
    _picture.setSize({self.bounds.size.width, self.bounds.size.height}, [self pixelsPerPoint]);
    _picture.setTimeAxis(_axis);
    _picture.layout();
    const kathos::ui::Rect &p = _picture.plot();
    _plotView.frame = NSMakeRect(p.x, p.y, p.w, p.h);
    _overlayView.frame = self.bounds;
    if (_picture.rows() != rows) _strip.redraw();
    for (size_t i = 0; i < _plotView.numberCount; ++i) [self placeNumber:i];
    [self showTiles];
    [_overlayView setNeedsDisplay:YES];
}

- (void)lineUp {
    const auto axis = [self timeAxis];
    if (axis == _axis) return;
    const double speed = _picture.pointsPerSecond();
    _axis = axis;
    [self layoutPlot];
    if (_picture.pointsPerSecond() != speed) [self clear];
}

- (void)setTopDb:(double)topDb {
    if (!_picture.setTopDb(topDb)) return;
    _strip.redraw();
    [_overlayView setNeedsDisplay:YES];
}

- (void)setSong:(BOOL)plays {
    if (_picture.setSong(plays)) [_overlayView setNeedsDisplay:YES];
}

- (void)rightEdgeGroupChanged { [self layoutPlot]; }

- (void)setFrameSize:(NSSize)newSize {
    [super setFrameSize:newSize];
    [self layoutPlot];
}

- (void)viewDidMoveToWindow {
    [super viewDidMoveToWindow];
    _picture.setProbe(std::nullopt);   // no mouseUp: when the view changes windows
    [self rebuildInk];
    [self layoutPlot];
}

- (void)viewDidChangeBackingProperties {
    [super viewDidChangeBackingProperties];
    // A column is a device pixel wide; another scale factor means another
    // density. Another screen may also have another colour space.
    [self clear];
    [self rebuildInk];
    [self layoutPlot];
}

#pragma mark - Tiles

- (void)append:(const Column &)column {
    if (_strip.append(column)) [_plotView addTile];
    if (!column.line.numbered) return;
    _numbers.add(_strip.end() - 1, column.line.bar);
    if (_picture.showsSong()) [self addNumber:_numbers.all().back()];
}

- (void)addNumber:(const kathos::ui::BarNumbers::Number &)number {
    [CATransaction begin];
    [CATransaction setDisableActions:YES];
    [_plotView addNumber:number.text font:_picture.numberFont() ink:_picture.numberColour() background:_picture.background() scale:[self pixelsPerPoint]];
    [self placeNumber:_plotView.numberCount - 1];
    [CATransaction commit];
}

// Right of its line, at the top.
- (void)placeNumber:(size_t)index {
    using kathos::ui::kBarNumberGap;
    const CGFloat x = static_cast<CGFloat>(_numbers.all()[index].column - _origin) / [self pixelsPerPoint];
    [_plotView placeNumber:index at:CGPointMake(x + kBarNumberGap, _picture.plot().h - kBarNumberGap - [_plotView numberSize:index].height)];
}

// In other colours or another size, or shown at all: _plotView has all of them or
// none.
- (void)rebuildNumbers {
    [_plotView dropNumbers:_plotView.numberCount];
    if (!_picture.showsSong()) return;
    for (const auto &number : _numbers.all()) [self addNumber:number];
}

- (void)flushWithPhase:(double)phase {
    _phase = phase;
    [self showTiles];
    // The wave moves on under the mouse.
    if (_picture.probing()) [_overlayView setNeedsDisplay:YES];
}

// Draw the tiles that changed and put all of them where they belong: each stays
// where it was placed, counted from `_origin`, and they move together.
- (void)showTiles {
    [CATransaction begin];
    [CATransaction setDisableActions:YES];
    const int64_t columns = _picture.columns();
    const CGFloat scale = [self pixelsPerPoint];
    const auto rows = static_cast<size_t>(_picture.rows());
    constexpr auto width = static_cast<size_t>(WaveformStrip::kTileColumns);
    [_plotView dropTiles:_strip.dropPassed(columns)];
    // Now and then from a new origin, so that the places stay small numbers.
    const bool all = _strip.end() - _origin > kMostFromOrigin || _strip.end() < _origin;
    if (all) _origin = _strip.end();
    // A number goes once its bar has left by more than its width.
    [_plotView dropNumbers:_numbers.dropBefore(_strip.end() - columns - static_cast<int64_t>(40.0 * scale))];
    for (size_t i = 0; all && i < _plotView.numberCount; ++i) [self placeNumber:i];
    for (size_t i = 0; i < _strip.tiles().size(); ++i) {
        const WaveformStrip::Tile &tile = _strip.tiles()[i];
        const bool whole = tile.taken == 0;
        if (tile.taken != tile.count && rows > 0) {
            // Kept from frame to frame for the newest tile, the only one that grows.
            if (whole) _pixels.resize(width * rows);
            _picture.drawTile(_strip, tile, _ink, _pixels.data());
            const size_t bytes = _pixels.size() * sizeof(uint32_t);
            if (auto *copy = static_cast<uint32_t *>(std::malloc(bytes))) {
                std::memcpy(copy, _pixels.data(), bytes);
                [_plotView setTile:i pixels:copy width:width height:rows space:_inkSpace];
                _strip.taken(i);
            }
        }
        if (all || whole) {
            [_plotView placeTile:i at:CGRectMake(static_cast<CGFloat>(tile.start - _origin) / scale, 0.0, width / scale, _picture.plot().h)];
        }
    }
    _plotView.shift = CGPointMake((static_cast<double>(columns - (_strip.end() - _origin)) - _phase) / scale, 0.0);
    [CATransaction commit];
}

- (void)clear {
    [_plotView clearTiles];
    [_plotView dropNumbers:_plotView.numberCount];
    _numbers.clear();
    _strip.clear();
    _phase = 0.0;
    _origin = 0;
}

- (void)drawOverlay {
    kathos::ui::Canvas canvas([[NSGraphicsContext currentContext] CGContext]);
    const NSRect t = self.toolbarRect;
    _picture.drawOverlay(canvas, _strip, _phase, {t.origin.x, t.origin.y, t.size.width, t.size.height});
}

#pragma mark - Mouse

- (BOOL)acceptsFirstMouse:(NSEvent *)event { return YES; }
- (BOOL)mouseDownCanMoveWindow { return NO; }

- (void)probeAt:(NSEvent *)event {
    const NSPoint p = [self convertPoint:event.locationInWindow fromView:nil];
    _picture.setProbe(kathos::ui::Point{p.x, p.y});
    [_overlayView setNeedsDisplay:YES];
}

// Hold the left button to read the wave under the cursor; drag to scrub.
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

namespace kathos::waveform {

struct WaveformView::Native {
    KathosWaveformView* view;
};

WaveformView::WaveformView(ui::Size size)
    : _native(std::make_unique<Native>(Native{[[KathosWaveformView alloc] initWithFrame:NSMakeRect(0, 0, size.w, size.h)]})) {}

WaveformView::~WaveformView() = default;

void WaveformView::applySettings(const WaveformSettings& settings) { [_native->view applySettings:settings]; }
void WaveformView::setTopDb(double topDb) { [_native->view setTopDb:topDb]; }
void WaveformView::setSong(bool plays) { [_native->view setSong:plays]; }
void WaveformView::lineUp() { [_native->view lineUp]; }
double WaveformView::pointsPerSecond() const { return [_native->view picture].pointsPerSecond(); }
double WaveformView::columnsPerSecond() const {
    return [_native->view picture].pointsPerSecond() * [_native->view pixelsPerPoint];
}
double WaveformView::secondsShown() const { return [_native->view picture].secondsShown(); }
double WaveformView::delay() const { return [_native->view picture].delay(); }
double WaveformView::plotInsetRight() const { return [_native->view picture].insetRight(); }
void WaveformView::append(const Column& column) { [_native->view append:column]; }
void WaveformView::flush(double phase) { [_native->view flushWithPhase:phase]; }
void WaveformView::flush() { [_native->view showTiles]; }
void* WaveformView::native() const { return (__bridge void*)_native->view; }

} // namespace kathos::waveform
