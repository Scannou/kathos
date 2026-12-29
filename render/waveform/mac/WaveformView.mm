//
//  WaveformView.mm
//  kathos-render
//

#include "kathos/render/WaveformView.h"

#import "kathos/render/AnimatedView.h"
#import "kathos/render/ThemeColor.h"
#import "kathos/render/TilesView.h"

#include "kathos/render/WaveformPicture.h"
#include "kathos/render/WaveformStrip.h"

#import <QuartzCore/QuartzCore.h>

#include <cstdlib>

using namespace kathos::waveform;

@interface KathosWaveformView : KathosAnimatedView
- (void)applySettings:(const WaveformSettings &)settings;
- (void)setTopDb:(double)topDb;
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
    double _phase;   // sub-column shift of the picture, 0..1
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
}

- (void)flushWithPhase:(double)phase {
    _phase = phase;
    [self showTiles];
    // The wave moves on under the mouse.
    if (_picture.probing()) [_overlayView setNeedsDisplay:YES];
}

// Draw the tiles that changed and put all of them where they belong.
- (void)showTiles {
    [CATransaction begin];
    [CATransaction setDisableActions:YES];
    const int64_t columns = _picture.columns();
    [_plotView dropTiles:_strip.dropPassed(columns)];
    const CGFloat scale = [self pixelsPerPoint];
    const size_t rows = static_cast<size_t>(_picture.rows());
    for (size_t i = 0; i < _strip.tiles().size(); ++i) {
        const WaveformStrip::Tile &tile = _strip.tiles()[i];
        const size_t count = static_cast<size_t>(tile.count);
        if (tile.changed && rows > 0) {
            if (auto *pixels = static_cast<uint32_t *>(std::malloc(count * rows * sizeof(uint32_t)))) {
                _picture.drawTile(_strip, tile, _ink, pixels);
                [_plotView setTile:i pixels:pixels width:count height:rows space:_inkSpace];
                _strip.taken(i);
            }
        }
        [_plotView placeTile:i at:CGRectMake(_strip.from(tile, columns, _phase) / scale, 0.0, tile.count / scale, _picture.plot().h)];
    }
    [CATransaction commit];
}

- (void)clear {
    [_plotView clearTiles];
    _strip.clear();
    _phase = 0.0;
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
void WaveformView::lineUp() { [_native->view lineUp]; }
double WaveformView::columnsPerSecond() const {
    return [_native->view picture].pointsPerSecond() * [_native->view pixelsPerPoint];
}
double WaveformView::secondsShown() const { return [_native->view picture].secondsShown(); }
double WaveformView::delay() const { return [_native->view picture].delay(); }
double WaveformView::plotInsetRight() const { return [_native->view picture].insetRight(); }
void WaveformView::append(const Column& column) { [_native->view append:column]; }
void WaveformView::flush(double phase) { [_native->view flushWithPhase:phase]; }
void* WaveformView::native() const { return (__bridge void*)_native->view; }

} // namespace kathos::waveform
