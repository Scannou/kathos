//
//  CompassView.mm
//  kathos-render
//

#import "kathos/render/CompassView.h"

#include "kathos/render/CompassPicture.h"

using namespace kathos::compass;

@interface KathosCompassLiveView : NSView
@property (nonatomic, copy, nullable) void (^drawHandler)(void);
@end

@implementation KathosCompassLiveView
- (BOOL)isFlipped { return YES; }
- (BOOL)isOpaque { return NO; }
- (NSView *)hitTest:(NSPoint)point { return nil; }
- (void)drawRect:(NSRect)dirtyRect {
    if (self.drawHandler) self.drawHandler();
}
@end

// The view draws the rings and guides, which only change with the settings
// or the size; the live view above it the spokes and the names.
@implementation KathosCompassView {
    CompassSettings _settings;
    const uint32_t *_colors;
    KathosCompassLiveView *_liveView;
}

- (instancetype)initWithFrame:(NSRect)frameRect {
    self = [super initWithFrame:frameRect];
    if (self) {
        self.wantsLayer = YES;
        self.layerContentsRedrawPolicy = NSViewLayerContentsRedrawOnSetNeedsDisplay;
        _liveView = [[KathosCompassLiveView alloc] initWithFrame:self.bounds];
        _liveView.autoresizingMask = NSViewWidthSizable | NSViewHeightSizable;
        _liveView.wantsLayer = YES;
        _liveView.layerContentsRedrawPolicy = NSViewLayerContentsRedrawOnSetNeedsDisplay;
        __weak KathosCompassView *weakSelf = self;
        _liveView.drawHandler = ^{ [weakSelf drawLive]; };
        [self addSubview:_liveView];
        [self reloadDisplay];
    }
    return self;
}

- (BOOL)isFlipped { return YES; }
- (BOOL)isOpaque { return NO; }

- (void)applySettings:(const CompassSettings &)settings {
    _settings = settings.sanitized();
    [self reloadDisplay];
}

- (void)reloadDisplay {
    _colors = [self isDarkAppearance] ? _settings.dark : _settings.light;
    [self setNeedsDisplay:YES];
    [_liveView setNeedsDisplay:YES];
}

- (void)refresh {
    [_liveView setNeedsDisplay:YES];
}

- (void)setFrameSize:(NSSize)newSize {
    [super setFrameSize:newSize];
    [self setNeedsDisplay:YES];
    [_liveView setNeedsDisplay:YES];
}

- (void)viewDidChangeEffectiveAppearance {
    [super viewDidChangeEffectiveAppearance];
    [self reloadDisplay];
}

#pragma mark - Drawing

- (CompassPicture)picture {
    return {{self.bounds.size.width, self.bounds.size.height}, _settings, _colors};
}

- (void)drawRect:(NSRect)dirtyRect {
    kathos::ui::Canvas canvas([[NSGraphicsContext currentContext] CGContext]);
    drawStill(canvas, [self picture]);
}

- (void)drawLive {
    if (!_engine) return;
    kathos::ui::Canvas canvas([[NSGraphicsContext currentContext] CGContext]);
    drawLive(canvas, [self picture], *_engine);
}

@end
