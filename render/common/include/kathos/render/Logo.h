//
//  Logo.h
//  kathos-render
//
//  The Kathos logo (LogoOutline.h) as an image and in a view. Objective-C++ only.
//

#pragma once

#import <Cocoa/Cocoa.h>

#include "kathos/render/LogoOutline.h"
#include "kathos/render/ObjCNames.h"

#include <cstdint>

NS_ASSUME_NONNULL_BEGIN

namespace kathos::ui {

// The logo at `height` points, filled with `color`.
NSImage* logoImage(LogoKind kind, CGFloat height, NSColor* color);

} // namespace kathos::ui

// Draws a logo scaled to fit its bounds (aspect kept, centred vertically,
// left-aligned), in the light or dark colour for its effective appearance.
@interface KathosLogoView : NSView
- (instancetype)initWithKind:(kathos::ui::LogoKind)kind;
@property (nonatomic) uint32_t lightColor;   // ARGB
@property (nonatomic) uint32_t darkColor;    // ARGB
// Clicked; the cursor becomes a pointing hand while this is set.
@property (nonatomic, copy, nullable) void (^onClick)(void);
// Width that keeps the logo's aspect ratio at `height`.
- (CGFloat)widthForHeight:(CGFloat)height;
@end

NS_ASSUME_NONNULL_END
