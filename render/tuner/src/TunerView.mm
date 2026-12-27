//
//  TunerView.mm
//  kathos-render
//

#import "kathos/render/TunerView.h"

#include "kathos/render/TunerPicture.h"

#include <cmath>
#include <optional>

using namespace kathos::tuner;

// Transparent view over the tuner for what changes every frame.
@interface KathosTunerLiveView : NSView
@property (nonatomic, copy, nullable) void (^drawHandler)(void);
@end

@implementation KathosTunerLiveView
- (BOOL)isFlipped { return YES; }
- (BOOL)isOpaque { return NO; }
- (NSView *)hitTest:(NSPoint)point { return nil; }   // clicks go to the tuner view
- (void)drawRect:(NSRect)dirtyRect {
    if (self.drawHandler) self.drawHandler();
}
@end

// The view draws what only changes with the settings or the size (scales,
// grid, labels); the live view above it the needle, the note and the line.
@implementation KathosTunerView {
    TunerSettings _settings;
    const uint32_t *_colors;   // _settings.light or .dark
    TunerPicture _picture;
    std::optional<TimeAxis> _lastAxis;   // the lined-up Spectrogram's, as last drawn
    KathosTunerLiveView *_liveView;
}

- (instancetype)initWithFrame:(NSRect)frameRect {
    self = [super initWithFrame:frameRect];
    if (self) {
        self.wantsLayer = YES;
        self.layerContentsRedrawPolicy = NSViewLayerContentsRedrawOnSetNeedsDisplay;
        _liveView = [[KathosTunerLiveView alloc] initWithFrame:self.bounds];
        _liveView.autoresizingMask = NSViewWidthSizable | NSViewHeightSizable;
        _liveView.wantsLayer = YES;
        _liveView.layerContentsRedrawPolicy = NSViewLayerContentsRedrawOnSetNeedsDisplay;
        __weak KathosTunerView *weakSelf = self;
        _liveView.drawHandler = ^{ [weakSelf drawLive]; };
        [self addSubview:_liveView];
        [self reloadDisplay];
    }
    return self;
}

- (BOOL)isFlipped { return YES; }
- (BOOL)isOpaque { return NO; }

- (void)applySettings:(const TunerSettings &)settings {
    _settings = settings.sanitized();
    [self reloadDisplay];
}

- (void)reloadDisplay {
    _colors = [self isDarkAppearance] ? _settings.dark : _settings.light;
    [self setNeedsDisplay:YES];
    [_liveView setNeedsDisplay:YES];
}

- (void)refresh {
    // A Spectrogram lined up with moved, resized or changed speed: the scale
    // and grid follow.
    const std::optional<TimeAxis> axis = [self timeAxis];
    if (axis != _lastAxis) {
        _lastAxis = axis;
        [self setNeedsDisplay:YES];
    }
    if (_engine && _picture.update(_settings, *_engine)) [self setNeedsDisplay:YES];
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

// The Spectrogram's time axis to line up with, in this view's coordinates.
- (std::optional<TimeAxis>)timeAxis {
    id<KathosTimeAxisSource> source = self.timeAxisSource;
    if (!source || !self.window) return std::nullopt;
    const NSRect plot = [source timeAxisPlotInWindow];
    if (NSIsEmptyRect(plot)) return std::nullopt;
    const NSRect mine = [self convertRect:plot fromView:nil];
    return TimeAxis{std::round(NSMinX(mine)), std::round(NSMaxX(mine)), [source timeAxisPointsPerSecond]};
}

- (TunerPicture::Frame)pictureFrame {
    return {{self.bounds.size.width, self.bounds.size.height}, _settings, _colors, [self timeAxis]};
}

- (double)historySpanSeconds {
    return _picture.historySeconds([self pictureFrame]);
}

#pragma mark - Drawing

- (void)drawRect:(NSRect)dirtyRect {
    kathos::ui::Canvas canvas([[NSGraphicsContext currentContext] CGContext]);
    _picture.drawStill(canvas, [self pictureFrame]);
}

- (void)drawLive {
    if (!_engine) return;
    kathos::ui::Canvas canvas([[NSGraphicsContext currentContext] CGContext]);
    const NSRect t = self.toolbarRect;
    _picture.drawLive(canvas, [self pictureFrame], *_engine, {t.origin.x, t.origin.y, t.size.width, t.size.height});
}

#pragma mark - Mouse

- (BOOL)acceptsFirstMouse:(NSEvent *)event { return YES; }

- (void)mouseDown:(NSEvent *)event {
    const NSPoint p = [self convertPoint:event.locationInWindow fromView:nil];
    if (!(event.modifierFlags & NSEventModifierFlagControl) && _picture.onScaleTag({p.x, p.y}) &&
        self.onToggleScale) {
        self.onToggleScale();
        return;
    }
    [super mouseDown:event];
}

@end
