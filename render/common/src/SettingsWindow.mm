//
//  SettingsWindow.mm
//  kathos-render
//

#import "kathos/render/SettingsWindow.h"

#import <QuartzCore/QuartzCore.h>

#include <algorithm>
#include <vector>

namespace {
    constexpr CGFloat kTabBarHeight = 36.0;
    // Wide enough for three columns of cards; the height follows each tab.
    constexpr NSSize kInitialSize = {1000.0, 760.0};
    constexpr NSSize kMinSize = {360.0, 280.0};
    constexpr CGFloat kGapToEditor = 12.0;
    constexpr double kResizeSeconds = 0.15;   // height change between tabs
    constexpr CGFloat kScreenMargin = 12.0;   // kept free around a first-time window

    NSRect screenFrame(NSWindow *window, NSWindow *_Nullable fallback) {
        NSScreen *screen = window.screen ? window.screen : fallback.screen;
        return (screen ? screen : NSScreen.mainScreen).visibleFrame;
    }
}

// Content view: the tab bar along the top (with more than one page), the
// selected page below it.
@interface KathosSettingsWindowContent : NSView
@property (nonatomic) BOOL showsTabs;
@property (nonatomic, strong, nullable) NSSegmentedControl *tabs;
@property (nonatomic, weak, nullable) NSView *page;
@end

@implementation KathosSettingsWindowContent

- (BOOL)isFlipped { return YES; }

// Behind the tab bar; each page draws its own background.
- (void)drawRect:(NSRect)dirtyRect {
    [NSColor.windowBackgroundColor setFill];
    NSRectFill(dirtyRect);
}

- (void)layout {
    [super layout];
    const NSRect b = self.bounds;
    CGFloat top = 0.0;
    self.tabs.hidden = !self.showsTabs;
    if (self.showsTabs) {
        [self.tabs sizeToFit];
        NSRect f = self.tabs.frame;
        f.origin = NSMakePoint(std::round((b.size.width - f.size.width) / 2.0),
                               std::round((kTabBarHeight - f.size.height) / 2.0));
        self.tabs.frame = f;
        top = kTabBarHeight;
    }
    self.page.frame = NSMakeRect(0.0, top, b.size.width, std::max<CGFloat>(0.0, b.size.height - top));
}

@end

@interface KathosSettingsWindow () <NSWindowDelegate>
@end

@implementation KathosSettingsWindow {
    struct Page {
        KathosSettingsPanel *panel;
        NSString *title;
        NSInteger order;
        void (^prepare)(void);
    };
    std::vector<Page> _pages;           // in tab order
    KathosSettingsPanel *_selected;
    KathosSettingsWindowContent *_content;
    BOOL _placed;                       // positioned beside an editor once
}

- (instancetype)initWithTitle:(NSString *)title {
    self = [super initWithContentRect:NSMakeRect(0, 0, kInitialSize.width, kInitialSize.height)
                            styleMask:NSWindowStyleMaskTitled | NSWindowStyleMaskClosable |
                                      NSWindowStyleMaskResizable | NSWindowStyleMaskUtilityWindow
                              backing:NSBackingStoreBuffered
                                defer:YES];
    if (!self) return nil;
    self.title = title;
    self.releasedWhenClosed = NO;
    self.floatingPanel = YES;
    // Over the host's windows, but not over other apps'.
    self.hidesOnDeactivate = YES;
    self.contentMinSize = kMinSize;
    self.delegate = self;

    _content = [[KathosSettingsWindowContent alloc] initWithFrame:NSMakeRect(0, 0, kInitialSize.width, kInitialSize.height)];
    _content.wantsLayer = YES;
    NSSegmentedControl *tabs = [NSSegmentedControl segmentedControlWithLabels:@[]
                                                                 trackingMode:NSSegmentSwitchTrackingSelectOne
                                                                       target:self
                                                                       action:@selector(tabChosen:)];
    tabs.controlSize = NSControlSizeRegular;
    _content.tabs = tabs;
    [_content addSubview:tabs];
    self.contentView = _content;
    return self;
}

#pragma mark - Pages

- (NSInteger)indexOfPage:(KathosSettingsPanel *)panel {
    for (size_t i = 0; i < _pages.size(); ++i) {
        if (_pages[i].panel == panel) return static_cast<NSInteger>(i);
    }
    return -1;
}

- (void)addPage:(KathosSettingsPanel *)page
       tabTitle:(NSString *)tabTitle
          order:(NSInteger)order
        prepare:(void (^)(void))prepare {
    if ([self indexOfPage:page] >= 0) return;
    Page p{page, [tabTitle copy], order, [prepare copy]};
    const auto at = std::find_if(_pages.begin(), _pages.end(), [order](const Page &q) { return q.order > order; });
    _pages.insert(at, p);
    page.hidden = YES;
    page.autoresizingMask = NSViewNotSizable;
    [_content addSubview:page];
    [self updateTabs];
}

- (void)removePage:(KathosSettingsPanel *)page {
    const NSInteger i = [self indexOfPage:page];
    if (i < 0) return;
    _pages.erase(_pages.begin() + i);
    [page removeFromSuperview];
    // Its rows act on an editor that is going. The menu of one of its popups
    // can still be open and choose an item later: then there is no row.
    [page setForm:{}];
    if (page == _selected) {
        _selected = nil;
        // Another tab takes its place; with none left the window goes.
        // Picked later: an editor going away removes its pages one after
        // another, and selecting (building) each next one would be wasted.
        if (_pages.empty()) {
            [self close];
        } else {
            __weak KathosSettingsWindow *weakSelf = self;
            dispatch_async(dispatch_get_main_queue(), ^{
                KathosSettingsWindow *window = weakSelf;
                if (!window || window->_selected || window->_pages.empty() || !window.visible) return;
                [window select:window->_pages.front().panel];
            });
        }
    }
    [self updateTabs];
}

- (void)updateTabs {
    NSSegmentedControl *tabs = _content.tabs;
    tabs.segmentCount = static_cast<NSInteger>(_pages.size());
    for (size_t i = 0; i < _pages.size(); ++i) {
        [tabs setLabel:_pages[i].title forSegment:static_cast<NSInteger>(i)];
        [tabs setWidth:0 forSegment:static_cast<NSInteger>(i)];
    }
    const NSInteger selected = _selected ? [self indexOfPage:_selected] : -1;
    if (selected >= 0) tabs.selectedSegment = selected;
    _content.showsTabs = _pages.size() > 1;
    _content.needsLayout = YES;
}

- (void)select:(KathosSettingsPanel *)page {
    const NSInteger i = [self indexOfPage:page];
    if (i < 0) return;
    if (_pages[static_cast<size_t>(i)].prepare) _pages[static_cast<size_t>(i)].prepare();
    for (const Page &p : _pages) p.panel.hidden = p.panel != page;
    _selected = page;
    _content.page = page;
    // The page's own appearance (each plugin instance has its own) for the
    // window around it too.
    self.appearance = page.appearance;
    _content.tabs.selectedSegment = i;
    _content.needsLayout = YES;
    [_content layoutSubtreeIfNeeded];
    [self fitToSelectedPage];
}

// As tall as the selected page needs, up to the screen's height, the
// window's top staying where it is (as macOS settings windows do when
// switching tabs). The width is the user's to choose.
- (void)fitToSelectedPage {
    if (!_selected) return;
    const NSRect screen = screenFrame(self, nil);
    const CGFloat tabs = _content.showsTabs ? kTabBarHeight : 0.0;
    const CGFloat width = [self contentRectForFrameRect:self.frame].size.width;
    const CGFloat wanted = tabs + [_selected fittingHeightForWidth:width];
    const NSRect current = self.frame;
    const CGFloat chrome = current.size.height - [self contentRectForFrameRect:current].size.height;
    const CGFloat height = std::round(std::clamp(wanted + chrome, kMinSize.height + chrome, screen.size.height));
    NSRect f = current;
    f.size.height = height;
    f.origin.y = std::max(NSMinY(screen), NSMaxY(current) - height);
    if (NSEqualRects(f, current)) return;
    if (!self.visible) {
        [self setFrame:f display:NO];
        return;
    }
    // Through the animator: setFrame:display:animate: runs the animation
    // before it returns, holding up every analyzer on screen meanwhile.
    [NSAnimationContext runAnimationGroup:^(NSAnimationContext *context) {
        context.duration = kResizeSeconds;
        context.timingFunction = [CAMediaTimingFunction functionWithName:kCAMediaTimingFunctionEaseInEaseOut];
        [[self animator] setFrame:f display:YES];
    }];
}

- (void)tabChosen:(NSSegmentedControl *)sender {
    const NSInteger i = sender.selectedSegment;
    if (i >= 0 && i < static_cast<NSInteger>(_pages.size())) [self select:_pages[static_cast<size_t>(i)].panel];
}

#pragma mark - Showing

- (void)showPage:(KathosSettingsPanel *)page besideWindow:(NSWindow *)editorWindow {
    if ([self indexOfPage:page] < 0) return;
    if (!_placed) {
        // Narrower on a small screen, so it does not start cut off.
        const NSRect screen = screenFrame(self, editorWindow);
        NSRect f = self.frame;
        f.size.width = std::min(f.size.width, screen.size.width - 2 * kScreenMargin);
        [self setFrame:f display:NO];
    }
    [self select:page];
    if (!_placed && editorWindow) {
        [self placeBeside:editorWindow];
        _placed = YES;
    }
    [self makeKeyAndOrderFront:nil];
}

- (BOOL)isShowingPage:(KathosSettingsPanel *)page {
    return self.visible && _selected == page;
}

// Right of the editor's window if that fits on its screen, else left of it,
// else over it; the tops aligned.
- (void)placeBeside:(NSWindow *)editor {
    const NSRect e = editor.frame;
    NSScreen *editorScreen = editor.screen;
    const NSRect screen = (editorScreen ? editorScreen : NSScreen.mainScreen).visibleFrame;
    NSRect f = self.frame;
    f.origin.y = std::max(NSMinY(screen), NSMaxY(e) - f.size.height);
    if (NSMaxX(e) + kGapToEditor + f.size.width <= NSMaxX(screen)) {
        f.origin.x = NSMaxX(e) + kGapToEditor;
    } else if (NSMinX(e) - kGapToEditor - f.size.width >= NSMinX(screen)) {
        f.origin.x = NSMinX(e) - kGapToEditor - f.size.width;
    } else {
        f.origin.x = NSMidX(e) - f.size.width / 2.0;
    }
    [self setFrame:f display:NO];
}

// Hidden pages tell their owners the settings are off screen.
- (void)windowWillClose:(NSNotification *)notification {
    for (const Page &p : _pages) p.panel.hidden = YES;
}

// Escape closes, as in other settings windows.
- (void)cancelOperation:(id)sender {
    [self close];
}

@end
