//
//  SettingsWindow.h
//  kathos-render
//
//  The window settings pages open in: a floating panel beside the editor,
//  with a tab per page when it holds several (Kathos Suite: one per shown
//  panel). Pages are KathosSettingsPanels; the window shows the selected one
//  and keeps the others hidden, so their owners can tell whether they are on
//  screen. Its height follows the selected tab (as tall as the page needs,
//  up to the screen), its top edge staying put; the width is the user's.
//  Objective-C++ only.
//

#pragma once

#import <Cocoa/Cocoa.h>

#import "kathos/render/SettingsPanel.h"

#include "kathos/render/ObjCNames.h"

NS_ASSUME_NONNULL_BEGIN

@interface KathosSettingsWindow : NSPanel

// `title` is the window's title ("Kathos Analyzer Settings").
- (instancetype)initWithTitle:(NSString *)title;

// Add a page under the tab `tabTitle`. Tabs are sorted by `order`.
// `prepare` runs each time the page is about to be shown (builds its form).
- (void)addPage:(KathosSettingsPanel *)page
       tabTitle:(NSString *)tabTitle
          order:(NSInteger)order
        prepare:(nullable void (^)(void))prepare;
// Remove a page; the window closes when its last shown page goes.
- (void)removePage:(KathosSettingsPanel *)page;

// Bring the window up on `page`'s tab. The first time, it is placed beside
// `editorWindow` (the window of the editor that asked).
- (void)showPage:(KathosSettingsPanel *)page besideWindow:(nullable NSWindow *)editorWindow;
// The window is on screen with `page`'s tab selected.
- (BOOL)isShowingPage:(KathosSettingsPanel *)page;

@end

NS_ASSUME_NONNULL_END
