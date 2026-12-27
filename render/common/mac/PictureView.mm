//
//  PictureView.mm
//  kathos-render
//

#include "kathos/render/PictureView.h"

#import "kathos/render/AnimatedView.h"

using namespace kathos::ui;

@interface KathosPictureLiveView : NSView
@property (nonatomic, copy, nullable) void (^drawHandler)(void);
@end

@implementation KathosPictureLiveView
- (BOOL)isFlipped { return YES; }
- (BOOL)isOpaque { return NO; }
- (NSView *)hitTest:(NSPoint)point { return nil; }
- (void)drawRect:(NSRect)dirtyRect {
    if (self.drawHandler) self.drawHandler();
}
@end

// The view draws the still layer, the live view above it the live one.
@interface KathosPictureView : KathosAnimatedView
// Cleared before the picture goes: the view can outlive it.
@property (nonatomic, nullable) LayeredPicture *picture;
- (void)redraw;
- (void)redrawLive;
@end

@implementation KathosPictureView {
    BOOL _dark;
    KathosPictureLiveView *_liveView;
}

- (instancetype)initWithFrame:(NSRect)frameRect {
    self = [super initWithFrame:frameRect];
    if (self) {
        self.wantsLayer = YES;
        self.layerContentsRedrawPolicy = NSViewLayerContentsRedrawOnSetNeedsDisplay;
        _liveView = [[KathosPictureLiveView alloc] initWithFrame:self.bounds];
        _liveView.autoresizingMask = NSViewWidthSizable | NSViewHeightSizable;
        _liveView.wantsLayer = YES;
        _liveView.layerContentsRedrawPolicy = NSViewLayerContentsRedrawOnSetNeedsDisplay;
        __weak KathosPictureView *weakSelf = self;
        _liveView.drawHandler = ^{ [weakSelf drawLive]; };
        [self addSubview:_liveView];
        [self redraw];
    }
    return self;
}

- (BOOL)isFlipped { return YES; }
- (BOOL)isOpaque { return NO; }

- (void)redraw {
    _dark = [self isDarkAppearance];
    [self setNeedsDisplay:YES];
    [self redrawLive];
}

- (void)redrawLive {
    [_liveView setNeedsDisplay:YES];
}

- (void)setFrameSize:(NSSize)newSize {
    [super setFrameSize:newSize];
    [self setNeedsDisplay:YES];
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
}

- (void)drawLive {
    if (!_picture) return;
    Canvas canvas([[NSGraphicsContext currentContext] CGContext]);
    _picture->drawLive(canvas, [self pictureSize], _dark);
}

@end

namespace kathos::ui {

struct PictureView::Native {
    KathosPictureView* view;
};

PictureView::PictureView(LayeredPicture& picture, Size size)
    : _native(std::make_unique<Native>(
          Native{[[KathosPictureView alloc] initWithFrame:NSMakeRect(0, 0, size.w, size.h)]})) {
    _native->view.picture = &picture;
}

PictureView::~PictureView() {
    _native->view.picture = nullptr;
}

void PictureView::redraw() { [_native->view redraw]; }
void PictureView::redrawLive() { [_native->view redrawLive]; }
void* PictureView::native() const { return (__bridge void*)_native->view; }

} // namespace kathos::ui
