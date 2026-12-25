//
//  EditorRootView.mm
//  kathos-render
//

#import "kathos/render/EditorRootView.h"

#import "kathos/render/AnimatedView.h"

#import "kathos/render/Menus.h"
#import "kathos/render/PixelSnap.h"

#include <kathos/core/Appearance.h>

#include <cmath>

namespace {
    constexpr CGFloat kToolbarInset = 8.0;
    constexpr CGFloat kUnderTitleBarExtra = 4.0;
    constexpr CGFloat kButtonSize = 30.0;   // each button a rounded chip
    constexpr CGFloat kButtonGap = 6.0;
    constexpr NSTimeInterval kFade = 0.15;
    constexpr CGFloat kGripSize = kathos::ui::kResizeGripSize;
}

@implementation KathosResizeGrip {
    NSPoint _start;        // screen location of the mouse down
    NSSize _startSize;     // editor size at the mouse down
}

- (BOOL)acceptsFirstMouse:(NSEvent *)event { return YES; }
- (BOOL)mouseDownCanMoveWindow { return NO; }

- (void)drawRect:(NSRect)dirtyRect {
    // Three diagonal ridges, as on a window's size box.
    [[NSColor.secondaryLabelColor colorWithAlphaComponent:0.7] setStroke];
    const CGFloat s = kGripSize;
    NSBezierPath *path = [NSBezierPath bezierPath];
    path.lineWidth = 1.0;
    for (CGFloat d : {4.0, 8.0, 12.0}) {
        [path moveToPoint:NSMakePoint(s - d, 2.0)];
        [path lineToPoint:NSMakePoint(s - 2.0, d)];
    }
    [path stroke];
}

- (void)resetCursorRects {
#if defined(__MAC_15_0) && __MAC_OS_X_VERSION_MAX_ALLOWED >= __MAC_15_0
    if (@available(macOS 15.0, *)) {
        [self addCursorRect:self.bounds
                     cursor:[NSCursor frameResizeCursorFromPosition:NSCursorFrameResizePositionBottomRight
                                                       inDirections:NSCursorFrameResizeDirectionsAll]];
    }
#endif
}

- (NSPoint)screenLocation:(NSEvent *)event {
    return [self.window convertPointToScreen:event.locationInWindow];
}

- (void)mouseDown:(NSEvent *)event {
    _start = [self screenLocation:event];
    _startSize = self.superview.bounds.size;
}

- (void)mouseDragged:(NSEvent *)event {
    if (!self.onResize) return;
    const NSPoint p = [self screenLocation:event];
    // Screen y grows upwards: dragging down makes the editor taller.
    const NSSize size = NSMakeSize(std::round(_startSize.width + p.x - _start.x),
                                   std::round(_startSize.height - (p.y - _start.y)));
    self.onResize(size);
}

- (void)rightMouseDown:(NSEvent *)event {}

@end

@implementation KathosEditorRootView {
    NSView *_content;
    KathosSettingsPanel *_panel;
    KathosSettingsWindow *_settingsWindow;   // nil until the settings first open
    BOOL _ownsSettingsWindow;
    NSView *_toolbar;
    NSVisualEffectView *_freezeChip;
    NSVisualEffectView *_settingsChip;
    NSArray<NSView *> *_accessoryChips;
    NSButton *_freezeButton;
    NSButton *_settingsButton;
    KathosResizeGrip *_grip;
    NSTrackingArea *_tracking;
    __weak NSMenu *_openMenu;   // the last menu shown: it may still be open
    BOOL _hovering;
    BOOL _toolbarShown;   // where the fade is heading; alphaValue lags during it
    BOOL _frozenShown;
    NSString *_title;
    NSString *_version;
    NSString *_description;
    NSString *_url;
    uint32_t _brandLight, _brandDark;
}

- (instancetype)initWithFrame:(NSRect)frame content:(NSView *)content title:(NSString *)title {
    self = [super initWithFrame:frame];
    if (!self) return nil;
    self.autoresizingMask = NSViewWidthSizable | NSViewHeightSizable;
    _title = [title copy];
    _version = @"";
    _description = @"";
    _url = @"";
    _brandLight = 0xFF1B8A3A;
    _brandDark = 0xFF4CFF7C;

    _content = content;
    _content.frame = self.bounds;
    _content.autoresizingMask = NSViewWidthSizable | NSViewHeightSizable;
    [self addSubview:_content];

    _toolbarInsetRight = kToolbarInset;
    _toolbar = [[NSView alloc] initWithFrame:NSZeroRect];
    _toolbar.alphaValue = 0.0;
    _freezeButton = [self toolbarButton:@"snowflake" tip:@"Freeze the display" action:@selector(freezePressed:)];
    _settingsButton = [self toolbarButton:@"slider.horizontal.3" tip:@"Settings" action:@selector(settingsPressed:)];
    _freezeChip = [self chipWithControl:_freezeButton];
    _settingsChip = [self chipWithControl:_settingsButton];
    _accessoryChips = @[];
    [_toolbar addSubview:_freezeChip];
    [_toolbar addSubview:_settingsChip];
    [self addSubview:_toolbar];

    _panel = [[KathosSettingsPanel alloc] initWithFrame:NSZeroRect title:title];
    _panel.hidden = YES;
    __weak KathosEditorRootView *weakSelf = self;
    _panel.onDone = ^{ [weakSelf hideSettings]; };
    _panel.onLogoClick = ^{ [weakSelf showAbout]; };

    _grip = [[KathosResizeGrip alloc] initWithFrame:NSZeroRect];
    _grip.toolTip = @"Drag to resize";
    _grip.hidden = YES;
    _grip.onResize = ^BOOL(NSSize size) {
        KathosEditorRootView *root = weakSelf;
        return root.requestResize ? root.requestResize(size) : NO;
    };
    [self addSubview:_grip];
    return self;
}

- (NSButton *)toolbarButton:(NSString *)symbol tip:(NSString *)tip action:(SEL)action {
    NSImage *image = [NSImage imageWithSystemSymbolName:symbol accessibilityDescription:tip];
    NSButton *b = [NSButton buttonWithImage:image target:self action:action];
    b.bordered = NO;
    b.toolTip = tip;
    b.contentTintColor = NSColor.secondaryLabelColor;
    b.frame = NSMakeRect(0, 0, kButtonSize, kButtonSize);
    return b;
}

// A rounded, thinly outlined square behind a toolbar control.
- (NSVisualEffectView *)chipWithControl:(NSView *)control {
    NSVisualEffectView *chip = [[NSVisualEffectView alloc] initWithFrame:NSMakeRect(0, 0, kButtonSize, kButtonSize)];
    chip.material = NSVisualEffectMaterialHUDWindow;
    chip.blendingMode = NSVisualEffectBlendingModeWithinWindow;
    chip.state = NSVisualEffectStateActive;
    chip.wantsLayer = YES;
    chip.layer.cornerRadius = 7.0;
    chip.layer.masksToBounds = YES;
    chip.layer.borderWidth = 1.0;
    chip.layer.borderColor = [NSColor colorWithWhite:1.0 alpha:0.14].CGColor;
    control.frame = chip.bounds;
    control.autoresizingMask = NSViewWidthSizable | NSViewHeightSizable;
    [chip addSubview:control];
    return chip;
}

- (void)setToolbarInsetRight:(CGFloat)inset {
    _toolbarInsetRight = inset;
    [self setNeedsLayout:YES];
}

- (void)setRequestResize:(BOOL (^)(NSSize))requestResize {
    _requestResize = [requestResize copy];
    _grip.hidden = _requestResize == nil;
}

- (void)setToolbarAccessories:(NSArray<NSView *> *)accessories {
    _toolbarAccessories = [accessories copy];
    for (NSView *chip in _accessoryChips) [chip removeFromSuperview];
    NSMutableArray<NSView *> *chips = [NSMutableArray array];
    for (NSView *accessory in _toolbarAccessories) {
        NSView *chip = [self chipWithControl:accessory];
        [_toolbar addSubview:chip];
        [chips addObject:chip];
    }
    _accessoryChips = chips;
    [self setNeedsLayout:YES];
}

- (NSView *)content { return _content; }
- (KathosSettingsPanel *)settingsPanel { return _panel; }
- (BOOL)settingsVisible { return [_settingsWindow isShowingPage:_panel]; }

- (void)setPresetMenu:(NSMenu * (^)(void))presetMenu {
    _presetMenu = [presetMenu copy];
    __weak KathosEditorRootView *weakSelf = self;
    _panel.presetMenu = nil;
    if (_presetMenu) _panel.presetMenu = ^NSMenu * { return [weakSelf settingsPresetMenu]; };
}

// The Presets menu of the settings page.
- (NSMenu *)settingsPresetMenu {
    NSMenu *menu = self.presetMenu();
    _openMenu = menu;
    return menu;
}

#pragma mark - Layout

- (void)layout {
    [super layout];
    [self snapContentToPixels];
    const NSRect b = self.bounds;
    NSArray<NSView *> *chips = [_accessoryChips arrayByAddingObjectsFromArray:@[_freezeChip, _settingsChip]];
    const CGFloat step = kButtonSize + kButtonGap;
    const CGFloat w = chips.count * step - kButtonGap, h = kButtonSize;
    // Top right; this view is not flipped. Under a hidden title bar (the
    // standalone apps) a little lower: the window's edge is right above.
    const CGFloat top = kToolbarInset + (self.safeAreaInsets.top > 0 ? kUnderTitleBarExtra : 0.0);
    _toolbar.frame = NSMakeRect(NSMaxX(b) - _toolbarInsetRight - w, NSMaxY(b) - top - h, w, h);
    for (NSUInteger i = 0; i < chips.count; ++i) chips[i].frame = NSMakeRect(i * step, 0.0, kButtonSize, kButtonSize);
    [self publishToolbarRect];
    _grip.frame = NSMakeRect(NSMaxX(b) - kGripSize, 0.0, kGripSize, kGripSize);
    [self.window invalidateCursorRectsForView:_grip];
}

// The host may place the editor between pixels; keep the drawing on whole ones.
- (void)snapContentToPixels {
    kathos::ui::pixelSnapContent(self, _content);
}

#pragma mark - Toolbar visibility

- (void)updateTrackingAreas {
    [super updateTrackingAreas];
    if (_tracking) [self removeTrackingArea:_tracking];
    _tracking = [[NSTrackingArea alloc]
        initWithRect:NSZeroRect
             options:NSTrackingMouseEnteredAndExited | NSTrackingActiveAlways | NSTrackingInVisibleRect
               owner:self
            userInfo:nil];
    [self addTrackingArea:_tracking];
}

- (void)mouseEntered:(NSEvent *)event {
    _hovering = YES;
    [self updateToolbar:YES];
}

- (void)mouseExited:(NSEvent *)event {
    _hovering = NO;
    [self updateToolbar:YES];
}

- (void)updateToolbar:(BOOL)animated {
    const BOOL frozen = self.isFrozen && self.isFrozen();
    _frozenShown = frozen;
    _freezeButton.contentTintColor = frozen ? NSColor.controlAccentColor : NSColor.secondaryLabelColor;
    _freezeButton.toolTip = frozen ? @"Frozen: click to resume" : @"Freeze the display";
    const CGFloat alpha = _hovering || frozen ? 1.0 : 0.0;
    _toolbarShown = alpha > 0.0;
    [self publishToolbarRect];
    if (_toolbar.alphaValue == alpha) return;
    if (!animated) {
        _toolbar.alphaValue = alpha;
        return;
    }
    [NSAnimationContext runAnimationGroup:^(NSAnimationContext *ctx) {
        ctx.duration = kFade;
        self->_toolbar.animator.alphaValue = alpha;
    }];
}

// The content keeps what it draws in its top-right corner clear of the
// toolbar while the toolbar shows (KathosAnimatedView.toolbarRect).
- (void)publishToolbarRect {
    if (![_content isKindOfClass:[KathosAnimatedView class]]) return;
    ((KathosAnimatedView *)_content).toolbarRect = _toolbarShown ? [self convertRect:_toolbar.frame toView:_content] : NSZeroRect;
}

#pragma mark - Actions

- (void)freezePressed:(id)sender {
    if (self.toggleFreeze) self.toggleFreeze();
    [self updateToolbar:NO];
}

- (void)settingsPressed:(id)sender {
    [self showSettings];
}

#pragma mark - Settings window

- (void)showSettings {
    [[self settingsWindow] showPage:_panel besideWindow:self.window];
}

- (void)hideSettings {
    if (self.settingsVisible) [_settingsWindow close];
}

// The window of the editor's own, made the first time the settings open.
- (KathosSettingsWindow *)settingsWindow {
    if (!_settingsWindow) {
        NSString *title = [NSString stringWithFormat:@"Kathos %@ Settings", _title];
        _settingsWindow = [[KathosSettingsWindow alloc] initWithTitle:title];
        _ownsSettingsWindow = YES;
        [self addPageTo:_settingsWindow order:0];
    }
    return _settingsWindow;
}

- (void)useSettingsWindow:(KathosSettingsWindow *)window order:(NSInteger)order {
    [self dropSettingsWindow];
    _settingsWindow = window;
    _ownsSettingsWindow = NO;
    [self addPageTo:window order:order];
}

- (void)addPageTo:(KathosSettingsWindow *)window order:(NSInteger)order {
    __weak KathosEditorRootView *weakSelf = self;
    [window addPage:_panel tabTitle:_title order:order prepare:^{ [weakSelf prepareSettings]; }];
}

// The page, built afresh each time it is shown.
- (void)prepareSettings {
    if (self.makeForm) [_panel setForm:self.makeForm()];
    // In its own window the page no longer inherits this editor's appearance.
    _panel.appearance = self.appearance;
}

- (void)dropSettingsWindow {
    if (!_settingsWindow) return;
    [_settingsWindow removePage:_panel];
    if (_ownsSettingsWindow) [_settingsWindow close];
    _settingsWindow = nil;
}

- (NSView *)dialogAnchor {
    return _settingsWindow.keyWindow && !_panel.hidden ? _panel : self;
}

// Removed for good (the host closed the editor): the settings go too.
- (void)viewWillMoveToSuperview:(NSView *)newSuperview {
    [super viewWillMoveToSuperview:newSuperview];
    if (newSuperview == nil) [self dropSettingsWindow];
}

// The host may destroy the editor from the event loop an open menu runs, or
// while a sheet of ours is on a window that stays.
- (void)detach {
    kathos::ui::disarmMenu(_openMenu);
    [_openMenu cancelTrackingWithoutAnimation];
    kathos::ui::closeDialogs(self);
    kathos::ui::closeDialogs(_panel);
    [self dropSettingsWindow];
    [self removeFromSuperview];
}

// The host hid the editor: its settings window goes away with it.
- (void)viewDidHide {
    [super viewDidHide];
    [self hideSettings];
}

- (void)refreshFreeze {
    if ((self.isFrozen && self.isFrozen()) != _frozenShown) [self updateToolbar:NO];
}

- (void)reloadSettings {
    if (!_panel.hidden) [_panel reload];
}

- (void)setAppearanceMode:(int)mode {
    switch (mode) {
        case kathos::AppearanceLight: self.appearance = [NSAppearance appearanceNamed:NSAppearanceNameAqua]; break;
        case kathos::AppearanceDark: self.appearance = [NSAppearance appearanceNamed:NSAppearanceNameDarkAqua]; break;
        default: self.appearance = nil; break;
    }
    _panel.appearance = self.appearance;
    if (self.settingsVisible) _settingsWindow.appearance = self.appearance;
}

#pragma mark - Brand

- (void)setVersion:(NSString *)version description:(NSString *)description url:(NSString *)url {
    _version = [version copy];
    _description = [description copy];
    _url = [url copy];
    _panel.version = [@"v" stringByAppendingString:version];
}

- (void)setBrandLightColor:(uint32_t)light darkColor:(uint32_t)dark {
    _brandLight = light;
    _brandDark = dark;
    [_panel setLogoLightColor:light darkColor:dark];
}

- (void)showAbout {
    kathos::ui::AboutInfo info;
    info.name = std::string("Kathos ") + _title.UTF8String;
    info.version = _version.UTF8String;
    info.description = _description.UTF8String;
    info.url = _url.UTF8String;
    info.lightColor = _brandLight;
    info.darkColor = _brandDark;
    kathos::ui::showAbout(info, self.dialogAnchor);
}

#pragma mark - Context menu

- (void)rightMouseDown:(NSEvent *)event {
    NSMenu *menu = [[NSMenu alloc] initWithTitle:@"Kathos"];
    menu.autoenablesItems = NO;
    __weak KathosEditorRootView *weakSelf = self;

    NSString *about = [NSString stringWithFormat:@"About Kathos %@\u2026", _title];
    [menu addItem:[KathosMenuItem itemWithTitle:about handler:^{ [weakSelf showAbout]; }]];
    [menu addItem:[NSMenuItem separatorItem]];

    KathosMenuItem *freeze = [KathosMenuItem itemWithTitle:@"Freeze" handler:^{ [weakSelf freezePressed:nil]; }];
    freeze.state = (self.isFrozen && self.isFrozen()) ? NSControlStateValueOn : NSControlStateValueOff;
    freeze.enabled = self.toggleFreeze != nil;
    [menu addItem:freeze];

    if (self.presetMenu) {
        NSMenuItem *presets = [[NSMenuItem alloc] initWithTitle:@"Presets" action:nil keyEquivalent:@""];
        presets.submenu = self.presetMenu();
        [menu addItem:presets];
    }
    [menu addItem:[NSMenuItem separatorItem]];
    [menu addItem:[KathosMenuItem itemWithTitle:@"Settings…" handler:^{ [weakSelf showSettings]; }]];
    if (self.extendMenu) self.extendMenu(menu);

    _openMenu = menu;
    [NSMenu popUpContextMenu:menu withEvent:event forView:self];
}

@end
