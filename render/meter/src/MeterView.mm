//
//  MeterView.mm
//  kathos-render (ported from foo_jl_levelmeter_mac LevelMeterView.mm)
//

#import "kathos/render/MeterView.h"

#include "kathos/render/MeterPicture.h"

// Transparent view over the meter for the parts that change every frame.
// The overlay view above it uses the same class.
@interface KathosMeterLiveView : NSView
@property (nonatomic, copy, nullable) void (^drawHandler)(void);
@end

@implementation KathosMeterLiveView
- (BOOL)isFlipped { return YES; }
- (BOOL)isOpaque { return NO; }
- (NSView *)hitTest:(NSPoint)point { return nil; }  // clicks go to the meter view
- (void)drawRect:(NSRect)dirtyRect {
    if (self.drawHandler) self.drawHandler();
}
@end

// The view draws the background, scales and names, which only change with
// the settings or the size; the live view above it draws the readings.
// Redrawing the scale text every frame cost more main-thread time than the
// readings themselves. The overlay view on top holds what the analog faces
// draw over their needles (pivot, glass, window shadow); it changes when the
// view does, not every frame.
@implementation KathosMeterView {
    kathos::meter::MeterPicture _picture;
    kathos::meter::MeterSettings _settings;
    kathos::meter::DisplaySettings _display;
    kathos::meter::Snapshot _snapshot;
    KathosMeterLiveView *_liveView;
    KathosMeterLiveView *_overlayView;
    bool _mono;   // last snapshot's source was mono (analog shows one face)
}

- (instancetype)initWithFrame:(NSRect)frameRect {
    self = [super initWithFrame:frameRect];
    if (self) {
        self.wantsLayer = YES;
        self.layerContentsRedrawPolicy = NSViewLayerContentsRedrawOnSetNeedsDisplay;

        _liveView = [[KathosMeterLiveView alloc] initWithFrame:self.bounds];
        _liveView.autoresizingMask = NSViewWidthSizable | NSViewHeightSizable;
        _liveView.wantsLayer = YES;
        _liveView.layerContentsRedrawPolicy = NSViewLayerContentsRedrawOnSetNeedsDisplay;
        __weak KathosMeterView *weakSelf = self;
        _liveView.drawHandler = ^{ [weakSelf drawPass:kathos::meter::Pass::Live]; };
        [self addSubview:_liveView];

        _overlayView = [[KathosMeterLiveView alloc] initWithFrame:self.bounds];
        _overlayView.autoresizingMask = NSViewWidthSizable | NSViewHeightSizable;
        _overlayView.wantsLayer = YES;
        _overlayView.layerContentsRedrawPolicy = NSViewLayerContentsRedrawOnSetNeedsDisplay;
        _overlayView.drawHandler = ^{ [weakSelf drawPass:kathos::meter::Pass::Overlay]; };
        [self addSubview:_overlayView];

        _mono = _snapshot.channels == 1;

        [self reloadDisplay];
    }
    return self;
}

- (BOOL)isFlipped { return YES; }   // the picture is drawn top-down
- (BOOL)isOpaque { return NO; }

- (void)applySettings:(const kathos::meter::MeterSettings &)settings {
    _settings = settings.sanitized();
    [self reloadDisplay];
}

- (void)reloadDisplay {
    _display = kathos::meter::displaySettings(_settings, [self isDarkAppearance]);
    [self setNeedsDisplay:YES];
    [_liveView setNeedsDisplay:YES];
    [_overlayView setNeedsDisplay:YES];
}

- (void)showSnapshot:(const kathos::meter::Snapshot &)snapshot {
    _snapshot = snapshot;
    // Mono and stereo sources lay the analog faces out differently, so the
    // still layers follow a change.
    const bool mono = snapshot.channels == 1;
    if (mono != _mono) {
        _mono = mono;
        [self setNeedsDisplay:YES];
        [_overlayView setNeedsDisplay:YES];
    }
    [_liveView setNeedsDisplay:YES];
}

- (void)setFrameSize:(NSSize)newSize {
    [super setFrameSize:newSize];
    [self setNeedsDisplay:YES];
    [_liveView setNeedsDisplay:YES];
    [_overlayView setNeedsDisplay:YES];
}

- (void)drawRect:(NSRect)dirtyRect {
    [self drawPass:kathos::meter::Pass::Static];
}

- (void)drawPass:(kathos::meter::Pass)pass {
    kathos::ui::Canvas canvas([[NSGraphicsContext currentContext] CGContext]);
    _picture.draw(canvas, {self.bounds.size.width, self.bounds.size.height}, _display, _snapshot, pass);
}

- (void)viewDidChangeEffectiveAppearance {
    [super viewDidChangeEffectiveAppearance];
    [self reloadDisplay];
}

#pragma mark - Mouse

- (BOOL)acceptsFirstMouse:(NSEvent *)event { return YES; }
- (BOOL)mouseDownCanMoveWindow { return NO; }

- (void)mouseDown:(NSEvent *)event {
    if (event.modifierFlags & NSEventModifierFlagControl) {
        [self rightMouseDown:event];  // ctrl-click opens the context menu
        return;
    }
    const NSPoint p = [self convertPoint:event.locationInWindow fromView:nil];
    switch (_picture.hitTest({p.x, p.y})) {
        case kathos::meter::HitArea::Peaks:
            if (self.onResetPeaks) self.onResetPeaks();
            break;
        case kathos::meter::HitArea::Loudness:
            if (self.onResetLoudness) self.onResetLoudness();
            break;
        case kathos::meter::HitArea::Reset:
            if (self.onResetLoudness) self.onResetLoudness();
            if (self.onResetPeaks) self.onResetPeaks();
            break;
        default:
            [super mouseDown:event];
            break;
    }
}

@end
