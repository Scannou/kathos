//
//  SettingsPanel.h
//  kathos-render
//
//  Settings page: a header with the Kathos lockup, the plugin's name and
//  version, a Presets button and Done, and below it the rows of a
//  kathos::ui::Form in a scrolling view: a card per section, in up to
//  three columns as the width allows, each row with its label above the
//  control and its help text below. Every edit goes through the row's
//  callbacks, then `onChange`, then the controls re-read their values (so
//  they show what the settings sanitised them to).
//  Objective-C++ only.
//

#pragma once

#import <Cocoa/Cocoa.h>

#include "kathos/render/Form.h"
#include "kathos/render/ObjCNames.h"

NS_ASSUME_NONNULL_BEGIN

@interface KathosSettingsPanel : NSView

// `title` is the plugin's name after the brand ("Analyzer").
- (instancetype)initWithFrame:(NSRect)frame title:(NSString *)title;

// Shown after the title, e.g. "v0.1.0".
@property (nonatomic, copy, nullable) NSString *version;
// The lockup's color per appearance (ARGB): the theme's main color.
- (void)setLogoLightColor:(uint32_t)light darkColor:(uint32_t)dark;
// The lockup was clicked.
@property (nonatomic, copy, nullable) void (^onLogoClick)(void);

// Replace the rows (builds the controls).
- (void)setForm:(kathos::ui::Form)form;
// Re-read every control's value, enabled and visible state.
- (void)reload;

// The page's height with nothing to scroll at `width`: the header plus
// every shown card. The settings window fits itself to it.
- (CGFloat)fittingHeightForWidth:(CGFloat)width;

// After any row's set.
@property (nonatomic, copy, nullable) void (^onChange)(void);
// Done was pressed.
@property (nonatomic, copy, nullable) void (^onDone)(void);
// The menu the Presets button shows, built each time it is pressed.
@property (nonatomic, copy, nullable) NSMenu * (^presetMenu)(void);

@end

NS_ASSUME_NONNULL_END
