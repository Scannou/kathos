//
//  AnimatedView.mm
//  kathos-render
//

#import "kathos/render/AnimatedView.h"

#import <QuartzCore/QuartzCore.h>

#include <kathos/core/DenormalGuard.h>

#include <algorithm>
#include <cstdlib>

// CADisplayLink retains its target; this weak trampoline keeps the link from
// holding the view alive.
@interface KathosDisplayLinkTarget : NSObject
@property (nonatomic, weak) KathosAnimatedView *view;
- (void)fire:(id)link;
@end

@interface KathosAnimatedView ()
- (void)frameAt:(double)timestamp;
@end

@implementation KathosDisplayLinkTarget
- (void)fire:(id)link {
    double t = CACurrentMediaTime();
    if (@available(macOS 14.0, *)) t = ((CADisplayLink *)link).timestamp;
    [self.view frameAt:t];
}
@end

namespace {
    // Shortest time between frames. On fast displays this takes every second
    // (or third) refresh: an even 60-90 fps instead of drawing at up to 240 Hz.
    constexpr double kMinFrameInterval = 0.0105;
}

@implementation KathosRightEdgeGroup {
    NSMapTable<NSView *, NSNumber *> *_needs;   // weak members
    CGFloat _most;
}

- (instancetype)init {
    self = [super init];
    if (self) _needs = [NSMapTable weakToStrongObjectsMapTable];
    return self;
}

- (CGFloat)member:(NSView *)member needs:(CGFloat)natural {
    NSNumber *old = [_needs objectForKey:member];
    if (!old || old.doubleValue != natural) [_needs setObject:@(natural) forKey:member];
    CGFloat most = 0.0;
    for (NSView *m in _needs) most = std::max<CGFloat>(most, [_needs objectForKey:m].doubleValue);
    if (most != _most) {
        _most = most;
        // Later, not from inside the caller's layout or drawing.
        NSArray<NSView *> *others = [_needs.keyEnumerator.allObjects
            filteredArrayUsingPredicate:[NSPredicate predicateWithBlock:^BOOL(id m, NSDictionary *) { return m != member; }]];
        dispatch_async(dispatch_get_main_queue(), ^{
            for (NSView *m in others) {
                if ([m respondsToSelector:@selector(rightEdgeGroupChanged)]) [(KathosAnimatedView *)m rightEdgeGroupChanged];
            }
        });
    }
    return most;
}

- (void)removeMember:(NSView *)member {
    [_needs removeObjectForKey:member];
}

@end

@implementation KathosAnimatedView {
    id _displayLink;   // CADisplayLink on macOS 14+
    NSTimer *_timer;
    double _lastFrame;
    BOOL _stopped;
}

- (void)dealloc {
    [self stopTimer];
}

- (void)setRightEdgeGroup:(KathosRightEdgeGroup *)group {
    if (group == _rightEdgeGroup) return;
    [_rightEdgeGroup removeMember:self];
    _rightEdgeGroup = group;
    [self rightEdgeGroupChanged];
}

- (CGFloat)rightInsetForNatural:(CGFloat)natural {
    return _rightEdgeGroup ? std::max(natural, [_rightEdgeGroup member:self needs:natural]) : natural;
}

- (NSRect)innerDivider { return NSZeroRect; }
- (BOOL)innerDividerMovesUpDown { return NO; }
- (std::pair<double, double>)innerDividerRange { return {0.0, 0.0}; }
- (void)takeInnerDivider {}
- (void)moveInnerDividerTo:(CGFloat)position {}

- (void)rightEdgeGroupChanged {
    [self setNeedsDisplay:YES];
}

- (void)setTimeAxisSource:(id<KathosTimeAxisSource>)source {
    if (source == _timeAxisSource) return;
    _timeAxisSource = source;
    [self setNeedsDisplay:YES];
    for (NSView *v in self.subviews) [v setNeedsDisplay:YES];
}

- (std::optional<kathos::ui::TimeAxis>)timeAxis {
    id<KathosTimeAxisSource> source = _timeAxisSource;
    if (!source || !self.window) return std::nullopt;
    const NSRect plot = [source timeAxisPlotInWindow];
    if (NSIsEmptyRect(plot)) return std::nullopt;
    const NSRect mine = [self convertRect:plot fromView:nil];
    return kathos::ui::TimeAxis{std::round(NSMinX(mine)), std::round(NSMaxX(mine)), [source timeAxisPointsPerSecond],
                                [source timeAxisDelay]};
}

- (void)setToolbarRect:(NSRect)rect {
    if (NSEqualRects(rect, _toolbarRect)) return;
    _toolbarRect = rect;
    [self setNeedsDisplay:YES];
    for (NSView *v in self.subviews) [v setNeedsDisplay:YES];
}

- (void)stopAnimating {
    _stopped = YES;
    self.onFrame = nil;
    [self stopTimer];
}

- (BOOL)isDarkAppearance {
    NSAppearanceName match = [self.effectiveAppearance
        bestMatchFromAppearancesWithNames:@[NSAppearanceNameAqua, NSAppearanceNameDarkAqua]];
    return [match isEqualToString:NSAppearanceNameDarkAqua];
}

- (void)viewDidMoveToWindow {
    [super viewDidMoveToWindow];
    if (self.window) [self startTimer];
    else [self stopTimer];
}

- (void)startTimer {
    [self stopTimer];
    if (_stopped || !self.window) return;
    _lastFrame = 0;

    // A display link fires in step with the screen's refresh, so each shown
    // frame carries exactly one update; a free-running timer drifts against
    // the refresh and shows repeated and skipped frames.
    KathosDisplayLinkTarget *target = [[KathosDisplayLinkTarget alloc] init];
    target.view = self;
    if (@available(macOS 14.0, *)) {
        CADisplayLink *link = [self displayLinkWithTarget:target selector:@selector(fire:)];
        link.preferredFrameRateRange = CAFrameRateRangeMake(60, 120, 60);
        [link addToRunLoop:[NSRunLoop mainRunLoop] forMode:NSRunLoopCommonModes];
        _displayLink = link;
        return;
    }
    _timer = [NSTimer timerWithTimeInterval:1.0 / 60.0
                                     target:target
                                   selector:@selector(fire:)
                                   userInfo:nil
                                    repeats:YES];
    [[NSRunLoop mainRunLoop] addTimer:_timer forMode:NSRunLoopCommonModes];
}

- (void)stopTimer {
    if (@available(macOS 14.0, *)) [(CADisplayLink *)_displayLink invalidate];
    _displayLink = nil;
    [_timer invalidate];
    _timer = nil;
}

- (void)frameAt:(double)timestamp {
    if (_lastFrame > 0 && timestamp - _lastFrame < kMinFrameInterval) return;
    _lastFrame = timestamp;

    NSWindow *window = self.window;
    if (!window || self.isHiddenOrHasHiddenAncestor) return;
    // kathos-snapshot captures windows that may sit behind others (another
    // app full screen); it sets KATHOS_IGNORE_OCCLUSION.
    static const bool ignoreOcclusion = std::getenv("KATHOS_IGNORE_OCCLUSION") != nullptr;
    if (!ignoreOcclusion && !(window.occlusionState & NSWindowOcclusionStateVisible)) return;

    @autoreleasepool {
        // The analyzers' filters and averages run down in here during silence.
        const kathos::DenormalGuard denormals;
        if (self.onFrame) self.onFrame(timestamp);
    }
}

@end
