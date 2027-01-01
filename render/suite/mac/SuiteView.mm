//
//  SuiteView.mm
//  kathos-render
//

#import "SuiteView.h"

#import <QuartzCore/QuartzCore.h>

#import "kathos/render/AnimatedView.h"
#import "kathos/render/EditorRootView.h"

#include <kathos/suite/SuiteDividers.h>

#include <algorithm>
#include <cmath>
#include <optional>
#include <utility>
#include <vector>

using kathos::suite::Layout;
using kathos::suite::SuiteDividers;

namespace {
    constexpr CGFloat kDividerGrab = 7.0;     // width of the strip that takes the mouse
    constexpr CGFloat kLightWidth = 3.0;      // of a line about to move as one
    constexpr CGFloat kHighlightInset = 4.0;
    constexpr CGFloat kDraggedAlpha = 0.5;

    NSRect rectOf(const kathos::suite::Rect &r) { return NSMakeRect(r.x, r.y, r.w, r.h); }
}

#pragma mark - Pane

// Holds one panel's editor and keeps it at its own size.
@interface KathosSuitePane : NSView
@end

@implementation KathosSuitePane

- (void)didAddSubview:(NSView *)subview {
    [super didAddSubview:subview];
    subview.frame = self.bounds;
}

- (void)resizeSubviewsWithOldSize:(NSSize)oldSize {
    for (NSView *subview in self.subviews) subview.frame = self.bounds;
}

@end

// The analyzer view in a pane (inside its editor), if it has one yet.
static KathosAnimatedView *analyzerViewIn(NSView *view) {
    if ([view isKindOfClass:[KathosAnimatedView class]]) return (KathosAnimatedView *)view;
    for (NSView *sub in view.subviews) {
        if (KathosAnimatedView *found = analyzerViewIn(sub)) return found;
    }
    return nil;
}

#pragma mark - Divider

// The strip over the gap between two panes, or over a panel's own divider. Says
// what the mouse does on it, its place along the split's axis in the superview's
// coordinates; what then moves is up to kathos::suite::SuiteDividers.
@interface KathosSuiteDivider : NSView
@property (nonatomic) BOOL sideBySide;
@property (nonatomic) BOOL lit;   // the whole line is taken by the next press
@property (nonatomic, copy, nullable) void (^onHover)(BOOL inside);
@property (nonatomic, copy, nullable) void (^onTake)(CGFloat position);
@property (nonatomic, copy, nullable) void (^onDrag)(CGFloat position);
@property (nonatomic, copy, nullable) void (^onLetGo)(void);
@end

// AppKit sends drags to the view that took the last mouse down. When the
// standalone app's hidden title bar takes a mouse down to move the window
// (its event monitor swallows it), the drags that follow come here, to the
// divider or handle used last. Each follows only drags it saw start.

@implementation KathosSuiteDivider {
    BOOL _tracking;  // between our own mouse down and mouse up
    NSTrackingArea *_hovering;
    CALayer *_light;
}

- (instancetype)initWithFrame:(NSRect)frame {
    self = [super initWithFrame:frame];
    if (!self) return nil;
    self.wantsLayer = YES;
    _light = [CALayer layer];
    _light.hidden = YES;
    [self.layer addSublayer:_light];
    return self;
}

- (BOOL)acceptsFirstMouse:(NSEvent *)event { return YES; }
- (BOOL)mouseDownCanMoveWindow { return NO; }

- (void)resetCursorRects {
    [self addCursorRect:self.bounds
                 cursor:_sideBySide ? NSCursor.resizeLeftRightCursor : NSCursor.resizeUpDownCursor];
}

- (void)updateTrackingAreas {
    [super updateTrackingAreas];
    if (_hovering) [self removeTrackingArea:_hovering];
    _hovering = [[NSTrackingArea alloc]
        initWithRect:NSZeroRect
             options:NSTrackingMouseEnteredAndExited | NSTrackingActiveAlways | NSTrackingInVisibleRect
               owner:self
            userInfo:nil];
    [self addTrackingArea:_hovering];
}

- (void)setLit:(BOOL)lit {
    _lit = lit;
    [self placeLight];
}

- (void)setFrame:(NSRect)frame {
    [super setFrame:frame];
    [self placeLight];
}

- (void)placeLight {
    [CATransaction begin];
    [CATransaction setDisableActions:YES];
    const NSRect b = self.bounds;
    _light.frame = _sideBySide ? NSInsetRect(b, (b.size.width - kLightWidth) / 2.0, 0.0)
                               : NSInsetRect(b, 0.0, (b.size.height - kLightWidth) / 2.0);
    _light.backgroundColor = NSColor.controlAccentColor.CGColor;
    _light.hidden = !_lit;
    [CATransaction commit];
}

- (CGFloat)position:(NSEvent *)event {
    const NSPoint p = [self.superview convertPoint:event.locationInWindow fromView:nil];
    return _sideBySide ? p.x : p.y;
}

- (void)mouseEntered:(NSEvent *)event {
    if (self.onHover) self.onHover(YES);
}

- (void)mouseExited:(NSEvent *)event {
    if (self.onHover) self.onHover(NO);
}

- (void)mouseDown:(NSEvent *)event {
    _tracking = YES;
    if (self.onTake) self.onTake([self position:event]);
}

- (void)mouseDragged:(NSEvent *)event {
    if (_tracking && self.onDrag) self.onDrag([self position:event]);
}

- (void)mouseUp:(NSEvent *)event {
    if (!_tracking) return;
    _tracking = NO;
    if (self.onLetGo) self.onLetGo();
}

- (void)rightMouseDown:(NSEvent *)event {}

@end

#pragma mark - Handle

// The toolbar control a panel is dragged by. A control, so that the
// standalone apps leave its clicks alone where a hidden title bar's top edge
// otherwise moves the window.
@interface KathosSuiteHandle : NSControl
// Every mouse move of a drag, then once more with `ended` at the mouse up.
@property (nonatomic, copy, nullable) void (^onDrag)(NSEvent *event, BOOL ended);
@end

@implementation KathosSuiteHandle {
    BOOL _tracking;  // between our own mouse down and mouse up
}

- (instancetype)initWithFrame:(NSRect)frame {
    self = [super initWithFrame:frame];
    if (!self) return nil;
    NSImage *image = [NSImage imageWithSystemSymbolName:@"arrow.up.and.down.and.arrow.left.and.right"
                               accessibilityDescription:@"Move this panel"];
    NSImageView *icon = [NSImageView imageViewWithImage:image];
    icon.contentTintColor = NSColor.secondaryLabelColor;
    icon.frame = self.bounds;
    icon.autoresizingMask = NSViewWidthSizable | NSViewHeightSizable;
    [self addSubview:icon];
    return self;
}

// The icon is only a picture: the handle takes the mouse.
- (NSView *)hitTest:(NSPoint)point {
    return [super hitTest:point] ? self : nil;
}

- (BOOL)acceptsFirstMouse:(NSEvent *)event { return YES; }
- (BOOL)mouseDownCanMoveWindow { return NO; }

- (void)resetCursorRects {
    [self addCursorRect:self.bounds cursor:NSCursor.openHandCursor];
}

- (void)mouseDown:(NSEvent *)event {
    [NSCursor.closedHandCursor push];
    _tracking = YES;
}

- (void)mouseDragged:(NSEvent *)event {
    if (_tracking && self.onDrag) self.onDrag(event, NO);
}

- (void)mouseUp:(NSEvent *)event {
    if (!_tracking) return;
    _tracking = NO;
    [NSCursor pop];
    if (self.onDrag) self.onDrag(event, YES);
}

- (void)rightMouseDown:(NSEvent *)event {}

@end

#pragma mark - Suite view

@implementation KathosSuiteView {
    Layout _layout;
    Layout::Arrangement _arrangement;
    NSMutableDictionary<NSNumber *, NSView *> *_panes;          // by panel
    NSMutableDictionary<NSNumber *, NSButton *> *_hideButtons;  // by panel
    NSMutableDictionary<NSString *, KathosRightEdgeGroup *> *_edgeGroups;   // by column ("left:right")
    NSMutableArray<KathosSuiteDivider *> *_dividers;               // as _lines.bars()
    SuiteDividers _lines;
    NSTimer *_resting;    // while the mouse is on a divider
    NSView *_highlight;   // where a dragged panel would land
    KathosResizeGrip *_grip;
    // The arrangement a panel drag would leave, while it is over a place to drop.
    std::optional<Layout> _drop;
}

- (instancetype)initWithFrame:(NSRect)frame {
    self = [super initWithFrame:frame];
    if (!self) return nil;
    self.autoresizingMask = NSViewWidthSizable | NSViewHeightSizable;
    _panes = [NSMutableDictionary dictionary];
    _hideButtons = [NSMutableDictionary dictionary];
    _dividers = [NSMutableArray array];

    // Above the panes and dividers, below the grip.
    _highlight = [[NSView alloc] initWithFrame:NSZeroRect];
    _highlight.wantsLayer = YES;
    _highlight.layer.cornerRadius = 6.0;
    _highlight.layer.borderWidth = 2.0;
    _highlight.hidden = YES;
    [self addSubview:_highlight];

    _grip = [[KathosResizeGrip alloc] initWithFrame:NSZeroRect];
    _grip.toolTip = @"Drag to resize";
    __weak KathosSuiteView *weakSelf = self;
    _grip.onResize = ^BOOL(NSSize size) {
        KathosSuiteView *suite = weakSelf;
        return suite.requestResize ? suite.requestResize(size) : NO;
    };
    [self addSubview:_grip];

    [self arrange];
    return self;
}

// As the layout's rectangles: y grows downwards.
- (BOOL)isFlipped { return YES; }

// Seen in the gaps between the panes.
- (void)drawRect:(NSRect)dirtyRect {
    [NSColor.windowBackgroundColor setFill];
    NSRectFill(dirtyRect);
}

- (void)rightMouseDown:(NSEvent *)event {}

#pragma mark - Layout

- (void)setLayout:(const Layout &)layout {
    _layout = layout;
    // A drag in flight was aimed at the old arrangement.
    _drop.reset();
    _highlight.hidden = YES;

    for (NSNumber *panel in _panes.allKeys) {
        if (_layout.contains(panel.intValue)) continue;
        [_panes[panel] removeFromSuperview];
        [_panes removeObjectForKey:panel];
        [_hideButtons removeObjectForKey:panel];
    }
    for (int panel : _layout.panels()) {
        if (_panes[@(panel)]) continue;
        NSView *pane = [[KathosSuitePane alloc] initWithFrame:NSZeroRect];
        [self addSubview:pane positioned:NSWindowBelow relativeTo:nil];
        _panes[@(panel)] = pane;
    }
    [self arrange];
}

- (NSView *)paneForPanel:(int)panel {
    return _panes[@(panel)];
}

- (void)setFrameSize:(NSSize)size {
    [super setFrameSize:size];
    [self arrange];
}

// Place the panes, the dividers and the grip for the current size.
- (void)arrange {
    const NSRect b = self.bounds;
    _arrangement = _layout.arrange(b.size.width, b.size.height);
    for (const Layout::Pane &p : _arrangement.panes) _panes[@(p.panel)].frame = rectOf(p.rect);

    [self placeDividers];

    const CGFloat grip = kathos::ui::kResizeGripSize;
    _grip.frame = NSMakeRect(NSMaxX(b) - grip, NSMaxY(b) - grip, grip, grip);
    [self.window invalidateCursorRectsForView:_grip];

    // The last panel cannot be hidden.
    for (NSButton *button in _hideButtons.allValues) button.enabled = _layout.count() > 1;

    [self lineUpColumns];
    // Again once panels added with this arrangement have their editors.
    __weak KathosSuiteView *later = self;
    dispatch_async(dispatch_get_main_queue(), ^{ [later lineUpColumns]; });
}

// A strip for every divider, those inside panels too.
- (void)placeDividers {
    __weak KathosSuiteView *weakSelf = self;
    std::vector<SuiteDividers::Inner> inner;
    for (const Layout::Pane &p : _arrangement.panes) {
        KathosAnimatedView *view = analyzerViewIn(_panes[@(p.panel)]);
        if (!view) continue;
        view.onInnerDividerChange = ^{
            // Not while the panel draws, which is when it finds out.
            dispatch_async(dispatch_get_main_queue(), ^{ [weakSelf placeDividers]; });
        };
        if (NSIsEmptyRect([view innerDivider])) continue;
        const NSRect at = [self convertRect:[view innerDivider] fromView:view];
        const bool sideBySide = ![view innerDividerMovesUpDown];
        SuiteDividers::Inner one{p.panel, sideBySide, p.rect};
        // As long as the panel: the rows' dividers then meet.
        if (sideBySide) {
            one.rect.x = NSMidX(at) - kathos::suite::kGap / 2.0;
            one.rect.w = kathos::suite::kGap;
        } else {
            one.rect.y = NSMidY(at) - kathos::suite::kGap / 2.0;
            one.rect.h = kathos::suite::kGap;
        }
        const auto [least, most] = [view innerDividerRange];
        const double origin = sideBySide ? p.rect.x : p.rect.y;
        one.least = origin + least;
        one.most = origin + most;
        inner.push_back(one);
    }
    _lines.show(_layout, self.bounds.size.width, self.bounds.size.height, std::move(inner));

    const auto &bars = _lines.bars();
    while (_dividers.count > bars.size()) {
        [_dividers.lastObject removeFromSuperview];
        [_dividers removeLastObject];
    }
    while (_dividers.count < bars.size()) {
        KathosSuiteDivider *divider = [[KathosSuiteDivider alloc] initWithFrame:NSZeroRect];
        const NSUInteger index = _dividers.count;
        divider.onHover = ^(BOOL inside) { [weakSelf mouse:inside atDivider:index]; };
        divider.onTake = ^(CGFloat position) { [weakSelf takeDivider:index at:position]; };
        divider.onDrag = ^(CGFloat position) { [weakSelf dragDividersTo:position]; };
        divider.onLetGo = ^{ [weakSelf letDividersGo]; };
        [self addSubview:divider positioned:NSWindowBelow relativeTo:_highlight];
        [_dividers addObject:divider];
    }
    for (NSUInteger i = 0; i < _dividers.count; ++i) {
        const SuiteDividers::Bar &bar = bars[i];
        KathosSuiteDivider *divider = _dividers[i];
        divider.sideBySide = bar.sideBySide;
        const CGFloat grow = (kDividerGrab - kathos::suite::kGap) / 2.0;
        divider.frame = bar.sideBySide ? NSInsetRect(rectOf(bar.rect), -grow, 0.0) : NSInsetRect(rectOf(bar.rect), 0.0, -grow);
        [self.window invalidateCursorRectsForView:divider];
    }
    [self lightDividers];
}

- (void)lightDividers {
    const auto &lit = _lines.lit();
    for (NSUInteger i = 0; i < _dividers.count; ++i) _dividers[i].lit = std::find(lit.begin(), lit.end(), i) != lit.end();
}

// Panels stacked in one column share a right-edge group, so that their plots
// end at the same x. Alone in a column, a panel has none.
- (void)lineUpColumns {
    NSMutableDictionary<NSString *, KathosRightEdgeGroup *> *groups = [NSMutableDictionary dictionary];
    NSMutableDictionary<NSNumber *, KathosRightEdgeGroup *> *groupOf = [NSMutableDictionary dictionary];
    for (const std::vector<int> &column : kathos::suite::stackedColumns(_arrangement)) {
        // Named after its place, to be kept from one arrangement to the next.
        const NSRect pane = _panes[@(column.front())].frame;
        NSString *key = [NSString stringWithFormat:@"%g:%g", NSMinX(pane), NSMaxX(pane)];
        KathosRightEdgeGroup *group = _edgeGroups[key];
        if (!group) group = [[KathosRightEdgeGroup alloc] init];
        groups[key] = group;
        for (int panel : column) groupOf[@(panel)] = group;
    }
    for (NSNumber *panel in _panes) analyzerViewIn(_panes[panel]).rightEdgeGroup = groupOf[panel];
    _edgeGroups = groups;
    [self lineUpTimeAxes];
}

// A Tuner that follows a Spectrogram draws its history along its time axis, and
// a Waveform its wave: the same edges of the plot and the same speed
// (KathosTimeAxisSource). Whether they then really line up (the Spectrogram
// scrolls sideways, there is room) they decide as they lay out.
- (void)lineUpTimeAxes {
    KathosAnimatedView *spectrogram = analyzerViewIn(_panes[@(kathos::suite::PanelSpectrogram)]);
    const bool source = [spectrogram conformsToProtocol:@protocol(KathosTimeAxisSource)];
    for (int panel : {kathos::suite::PanelTuner, kathos::suite::PanelWaveform}) {
        const bool linked = source && kathos::suite::followsSpectrogram(_arrangement, panel);
        analyzerViewIn(_panes[@(panel)]).timeAxisSource = linked ? (id<KathosTimeAxisSource>)spectrogram : nil;
    }
}

- (void)edit:(const Layout &)layout {
    if (self.onLayoutEdit) self.onLayoutEdit(layout);
}

- (void)requestLayout:(const Layout &)layout {
    const Layout next = layout;
    __weak KathosSuiteView *weakSelf = self;
    dispatch_async(dispatch_get_main_queue(), ^{ [weakSelf edit:next]; });
}

#pragma mark - Dividers

- (void)mouse:(BOOL)inside atDivider:(NSUInteger)index {
    if (_lines.hover(inside ? std::optional<size_t>(index) : std::nullopt, CACurrentMediaTime())) [self lightDividers];
    if (!_lines.resting() || _resting) return;
    __weak KathosSuiteView *weakSelf = self;
    _resting = [NSTimer timerWithTimeInterval:0.1 repeats:YES block:^(NSTimer *timer) {
        KathosSuiteView *suite = weakSelf;
        if (suite) [suite restOnDivider];
        else [timer invalidate];
    }];
    [NSRunLoop.mainRunLoop addTimer:_resting forMode:NSRunLoopCommonModes];
}

- (void)restOnDivider {
    if (_lines.tick(CACurrentMediaTime())) [self lightDividers];
    if (_lines.resting()) return;
    [_resting invalidate];
    _resting = nil;
}

- (void)takeDivider:(NSUInteger)index at:(CGFloat)position {
    _lines.take(index, position);
    for (const int panel : _lines.heldPanels()) [analyzerViewIn(_panes[@(panel)]) takeInnerDivider];
}

- (void)dragDividersTo:(CGFloat)position {
    const SuiteDividers::Move move = _lines.drag(position);
    for (const auto &[panel, middle] : move.inner) {
        const NSRect pane = _panes[@(panel)].frame;
        KathosAnimatedView *view = analyzerViewIn(_panes[@(panel)]);
        [view moveInnerDividerTo:middle - ([view innerDividerMovesUpDown] ? NSMinY(pane) : NSMinX(pane))];
    }
    if (move.layout) [self edit:*move.layout];
}

- (void)letDividersGo {
    if (_lines.letGo()) [self lightDividers];
}

#pragma mark - Panel toolbar

- (NSArray<NSView *> *)toolbarItemsForPanel:(int)panel {
    __weak KathosSuiteView *weakSelf = self;
    KathosSuiteHandle *handle = [[KathosSuiteHandle alloc] initWithFrame:NSZeroRect];
    handle.toolTip = @"Drag to move this panel";
    handle.onDrag = ^(NSEvent *event, BOOL ended) { [weakSelf panel:panel draggedWith:event ended:ended]; };

    NSImage *image = [NSImage imageWithSystemSymbolName:@"xmark" accessibilityDescription:@"Hide this panel"];
    NSButton *hide = [NSButton buttonWithImage:image target:self action:@selector(hidePressed:)];
    hide.bordered = NO;
    hide.toolTip = @"Hide this panel (right-click to show it again)";
    hide.contentTintColor = NSColor.secondaryLabelColor;
    hide.tag = panel;
    hide.enabled = _layout.count() > 1;
    _hideButtons[@(panel)] = hide;
    return @[handle, hide];
}

- (void)hidePressed:(NSButton *)sender {
    Layout next = _layout;
    if (next.remove(static_cast<int>(sender.tag))) [self requestLayout:next];
}

#pragma mark - Moving a panel

- (void)panel:(int)panel draggedWith:(NSEvent *)event ended:(BOOL)ended {
    NSView *pane = _panes[@(panel)];
    if (ended) {
        pane.alphaValue = 1.0;
        _highlight.hidden = YES;
        // Taken first: showing the new arrangement forgets the drop.
        const std::optional<Layout> drop = _drop;
        _drop.reset();
        if (drop) [self edit:*drop];
        return;
    }
    pane.alphaValue = kDraggedAlpha;
    const NSPoint at = [self convertPoint:event.locationInWindow fromView:nil];
    _drop = _layout.dropped(panel, at.x, at.y, self.bounds.size.width, self.bounds.size.height);
    if (!_drop) {
        _highlight.hidden = YES;
        return;
    }
    // Light up exactly where the panel would be.
    const NSRect b = self.bounds;
    for (const Layout::Pane &p : _drop->arrange(b.size.width, b.size.height).panes) {
        if (p.panel != panel) continue;
        NSColor *accent = NSColor.controlAccentColor;
        _highlight.layer.backgroundColor = [accent colorWithAlphaComponent:0.25].CGColor;
        _highlight.layer.borderColor = accent.CGColor;
        _highlight.frame = NSInsetRect(rectOf(p.rect), kHighlightInset, kHighlightInset);
        _highlight.hidden = NO;
    }
}

@end
