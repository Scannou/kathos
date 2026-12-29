//
//  SuiteView.mm
//  kathos-render
//

#import "SuiteView.h"

#import "kathos/render/AnimatedView.h"
#import "kathos/render/EditorRootView.h"

#include <algorithm>
#include <cmath>
#include <optional>

using kathos::suite::Layout;

namespace {
    constexpr CGFloat kDividerGrab = 7.0;     // width of the strip that takes the mouse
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

#pragma mark - Divider

// The strip over the gap between two panes. Reports where a drag wants the
// gap's middle, along the split's axis, in the superview's coordinates.
@interface KathosSuiteDivider : NSView
@property (nonatomic) BOOL sideBySide;
@property (nonatomic, copy, nullable) void (^onDrag)(CGFloat position);
@end

// AppKit sends drags to the view that took the last mouse down. When the
// standalone app's hidden title bar takes a mouse down to move the window
// (its event monitor swallows it), the drags that follow come here, to the
// divider or handle used last. Each follows only drags it saw start.

@implementation KathosSuiteDivider {
    CGFloat _grab;   // from the strip's middle to the mouse, at the mouse down
    BOOL _tracking;  // between our own mouse down and mouse up
}

- (BOOL)acceptsFirstMouse:(NSEvent *)event { return YES; }
- (BOOL)mouseDownCanMoveWindow { return NO; }

- (void)resetCursorRects {
    [self addCursorRect:self.bounds
                 cursor:_sideBySide ? NSCursor.resizeLeftRightCursor : NSCursor.resizeUpDownCursor];
}

- (CGFloat)position:(NSEvent *)event {
    const NSPoint p = [self.superview convertPoint:event.locationInWindow fromView:nil];
    return _sideBySide ? p.x : p.y;
}

- (void)mouseDown:(NSEvent *)event {
    _grab = [self position:event] - (_sideBySide ? NSMidX(self.frame) : NSMidY(self.frame));
    _tracking = YES;
}

- (void)mouseDragged:(NSEvent *)event {
    if (_tracking && self.onDrag) self.onDrag([self position:event] - _grab);
}

- (void)mouseUp:(NSEvent *)event {
    _tracking = NO;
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
    NSMutableArray<KathosSuiteDivider *> *_dividers;               // as in _arrangement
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

    const NSUInteger count = _arrangement.dividers.size();
    while (_dividers.count > count) {
        [_dividers.lastObject removeFromSuperview];
        [_dividers removeLastObject];
    }
    __weak KathosSuiteView *weakSelf = self;
    while (_dividers.count < count) {
        KathosSuiteDivider *divider = [[KathosSuiteDivider alloc] initWithFrame:NSZeroRect];
        const NSUInteger index = _dividers.count;
        divider.onDrag = ^(CGFloat position) { [weakSelf dividerAt:index draggedTo:position]; };
        [self addSubview:divider positioned:NSWindowBelow relativeTo:_highlight];
        [_dividers addObject:divider];
    }
    for (NSUInteger i = 0; i < count; ++i) {
        const Layout::Divider &d = _arrangement.dividers[i];
        KathosSuiteDivider *divider = _dividers[i];
        divider.sideBySide = d.sideBySide;
        const CGFloat grow = (kDividerGrab - kathos::suite::kGap) / 2.0;
        divider.frame = d.sideBySide ? NSInsetRect(rectOf(d.rect), -grow, 0.0) : NSInsetRect(rectOf(d.rect), 0.0, -grow);
        [self.window invalidateCursorRectsForView:divider];
    }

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

// The analyzer view in a pane (inside its editor), if it has one yet.
static KathosAnimatedView *analyzerViewIn(NSView *view) {
    if ([view isKindOfClass:[KathosAnimatedView class]]) return (KathosAnimatedView *)view;
    for (NSView *sub in view.subviews) {
        if (KathosAnimatedView *found = analyzerViewIn(sub)) return found;
    }
    return nil;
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

- (void)dividerAt:(NSUInteger)index draggedTo:(CGFloat)position {
    if (index >= _arrangement.dividers.size()) return;
    const Layout::Divider &d = _arrangement.dividers[index];
    Layout next = _layout;
    next.setRatio(d.split, d.ratioAt(position));
    [self edit:next];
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
