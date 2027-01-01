//
//  PictureView.mm
//  kathos-render
//

#include "kathos/render/PictureView.h"

#import "kathos/render/AnimatedView.h"

#include <cmath>

using namespace kathos::ui;

// A transparent layer over the still one: the live layer or the overlay.
@interface KathosPictureLayerView : NSView
@property (nonatomic, copy, nullable) void (^drawHandler)(void);
@end

@implementation KathosPictureLayerView
- (BOOL)isFlipped { return YES; }
- (BOOL)isOpaque { return NO; }
- (NSView *)hitTest:(NSPoint)point { return nil; }   // the mouse is the picture view's
- (void)drawRect:(NSRect)dirtyRect {
    if (self.drawHandler) self.drawHandler();
}
@end

// The view draws the still layer, the views above it the others.
@interface KathosPictureView : KathosAnimatedView
- (instancetype)initWithFrame:(NSRect)frameRect options:(PictureView::Options)options;
// Cleared before the picture goes: the view can outlive it.
@property (nonatomic, nullable) LayeredPicture *picture;
- (void)redraw;
- (void)redrawStill;
- (void)redrawLive;
@end

@implementation KathosPictureView {
    PictureView::Mouse _mouse;
    BOOL _hover;              // the picture follows the mouse
    NSTrackingArea *_tracking;
    BOOL _dark;
    BOOL _dragging;           // the picture follows the mouse
    NSRect _dragArea;         // as last drawn: where the cursor says so
    BOOL _dragsUpDown;
    std::pair<double, double> _dragRange;
    KathosPictureLayerView *_liveView;
    KathosPictureLayerView *_overlayView;   // nil without an overlay
}

- (instancetype)initWithFrame:(NSRect)frameRect options:(PictureView::Options)options {
    self = [super initWithFrame:frameRect];
    if (self) {
        _mouse = options.mouse;
        _hover = options.hover;
        self.wantsLayer = YES;
        self.layerContentsRedrawPolicy = NSViewLayerContentsRedrawOnSetNeedsDisplay;
        __weak KathosPictureView *weakSelf = self;
        _liveView = [self addLayerView:^{ [weakSelf drawLive]; }];
        if (options.overlay) _overlayView = [self addLayerView:^{ [weakSelf drawOverlay]; }];
        [self redraw];
    }
    return self;
}

- (KathosPictureLayerView *)addLayerView:(void (^)(void))draw {
    KathosPictureLayerView *view = [[KathosPictureLayerView alloc] initWithFrame:self.bounds];
    view.autoresizingMask = NSViewWidthSizable | NSViewHeightSizable;
    view.wantsLayer = YES;
    view.layerContentsRedrawPolicy = NSViewLayerContentsRedrawOnSetNeedsDisplay;
    view.drawHandler = draw;
    [self addSubview:view];
    return view;
}

- (BOOL)isFlipped { return YES; }
- (BOOL)isOpaque { return NO; }

- (void)redraw {
    _dark = [self isDarkAppearance];
    [self redrawStill];
    [self redrawLive];
}

- (void)redrawStill {
    [self setNeedsDisplay:YES];
    [_overlayView setNeedsDisplay:YES];
}

- (void)redrawLive {
    [_liveView setNeedsDisplay:YES];
}

- (void)setFrameSize:(NSSize)newSize {
    [super setFrameSize:newSize];
    [self redrawStill];
    [self redrawLive];
}

- (void)viewDidChangeEffectiveAppearance {
    [super viewDidChangeEffectiveAppearance];
    [self redraw];
}

- (kathos::ui::Size)pictureSize {
    return {self.bounds.size.width, self.bounds.size.height};
}

- (void)drawRect:(NSRect)dirtyRect {
    if (!_picture) return;
    Canvas canvas([[NSGraphicsContext currentContext] CGContext]);
    _picture->drawStill(canvas, [self pictureSize], _dark);
    const kathos::ui::Rect drag = _picture->dragArea();
    const NSRect area = NSMakeRect(drag.x, drag.y, drag.w, drag.h);
    const BOOL upDown = _picture->dragsUpDown();
    const std::pair<double, double> range = _picture->dragRange();
    if (NSEqualRects(area, _dragArea) && upDown == _dragsUpDown && range == _dragRange) return;
    _dragArea = area;
    _dragsUpDown = upDown;
    _dragRange = range;
    [self.window invalidateCursorRectsForView:self];
    if (self.onInnerDividerChange) self.onInnerDividerChange();
}

- (NSRect)innerDivider { return _dragArea; }
- (BOOL)innerDividerMovesUpDown { return _dragsUpDown; }
- (std::pair<double, double>)innerDividerRange { return _dragRange; }

- (void)takeInnerDivider {
    if (_picture) _picture->press({NSMidX(_dragArea), NSMidY(_dragArea)});
}

- (void)moveInnerDividerTo:(CGFloat)position {
    if (!_picture) return;
    _picture->drag(_dragsUpDown ? kathos::ui::Point{NSMidX(_dragArea), position} : kathos::ui::Point{position, NSMidY(_dragArea)});
}

- (void)resetCursorRects {
    [super resetCursorRects];
    if (NSIsEmptyRect(_dragArea)) return;
    [self addCursorRect:_dragArea cursor:_dragsUpDown ? NSCursor.resizeUpDownCursor : NSCursor.resizeLeftRightCursor];
}

- (void)drawLive {
    if (!_picture) return;
    Canvas canvas([[NSGraphicsContext currentContext] CGContext]);
    _picture->drawLive(canvas, [self pictureSize], _dark);
}

- (void)drawOverlay {
    if (!_picture) return;
    Canvas canvas([[NSGraphicsContext currentContext] CGContext]);
    _picture->drawOverlay(canvas, [self pictureSize], _dark);
}

- (void)updateTrackingAreas {
    [super updateTrackingAreas];
    if (!_hover) return;
    if (_tracking) [self removeTrackingArea:_tracking];
    _tracking = [[NSTrackingArea alloc]
        initWithRect:NSZeroRect
             options:NSTrackingMouseEnteredAndExited | NSTrackingMouseMoved | NSTrackingActiveAlways |
                     NSTrackingInVisibleRect
               owner:self
            userInfo:nil];
    [self addTrackingArea:_tracking];
}

- (void)mouseAt:(NSEvent *)event {
    if (!_hover || !_picture) return;
    const NSPoint p = [self convertPoint:event.locationInWindow fromView:nil];
    _picture->hover(kathos::ui::Point{p.x, p.y});
}

- (void)mouseGone {
    if (_hover && _picture) _picture->hover(std::nullopt);
}

- (void)mouseEntered:(NSEvent *)event {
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

// No mouseExited: comes when the view changes windows or is hidden.
- (void)viewDidMoveToWindow {
    [super viewDidMoveToWindow];
    [self mouseGone];
}

- (void)viewDidHide {
    [super viewDidHide];
    [self mouseGone];
}

- (BOOL)acceptsFirstMouse:(NSEvent *)event { return _mouse != PictureView::Mouse::Unused; }

- (BOOL)mouseDownCanMoveWindow {
    return _mouse == PictureView::Mouse::Owned ? NO : [super mouseDownCanMoveWindow];
}

- (void)mouseDown:(NSEvent *)event {
    const bool control = (event.modifierFlags & NSEventModifierFlagControl) != 0;
    if (control && _mouse == PictureView::Mouse::Owned) {
        [self rightMouseDown:event];   // ctrl-click opens the editor's menu
        return;
    }
    const NSPoint p = [self convertPoint:event.locationInWindow fromView:nil];
    _dragging = !control && _picture && _picture->dragArea().contains({p.x, p.y});
    if (!control && _picture && _picture->press({p.x, p.y})) return;
    [super mouseDown:event];
}

- (void)mouseDragged:(NSEvent *)event {
    if (!_dragging || !_picture) {
        [super mouseDragged:event];
        return;
    }
    const NSPoint p = [self convertPoint:event.locationInWindow fromView:nil];
    _picture->drag({p.x, p.y});
}

- (void)mouseUp:(NSEvent *)event {
    if (_dragging) _dragging = NO;
    else [super mouseUp:event];
}

@end

namespace kathos::ui {

struct PictureView::Native {
    KathosPictureView* view;
};

PictureView::PictureView(LayeredPicture& picture, Size size, Options options)
    : _native(std::make_unique<Native>(
          Native{[[KathosPictureView alloc] initWithFrame:NSMakeRect(0, 0, size.w, size.h) options:options]})) {
    _native->view.picture = &picture;
}

PictureView::~PictureView() {
    _native->view.picture = nullptr;
}

void PictureView::redraw() { [_native->view redraw]; }
void PictureView::redrawStill() { [_native->view redrawStill]; }
void PictureView::redrawLive() { [_native->view redrawLive]; }

Size PictureView::size() const {
    const NSSize size = _native->view.bounds.size;
    return {size.width, size.height};
}

Rect PictureView::toolbar() const {
    const NSRect t = _native->view.toolbarRect;
    return {t.origin.x, t.origin.y, t.size.width, t.size.height};
}

std::optional<TimeAxis> PictureView::timeAxis() const { return [_native->view timeAxis]; }
void* PictureView::native() const { return (__bridge void*)_native->view; }

} // namespace kathos::ui
