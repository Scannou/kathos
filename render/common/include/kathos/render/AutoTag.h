//
//  AutoTag.h
//  kathos-render
//
//  "AUTO" in the top-right corner of a plot while auto gain moves its dB
//  scale (Kathos Analyzer, Kathos Spectrogram): small, in the label colour, on a
//  backing of the panel colour so it stays readable over the picture.
//  While the editor's hover toolbar would cover it (`toolbar`, see
//  KathosAnimatedView.toolbarRect), it sits just left of the toolbar,
//  centred on its row. Objective-C++ only.
//

#pragma once

#import <Cocoa/Cocoa.h>

#include <algorithm>
#include <cmath>

namespace kathos::ui {

// A small tag ("AUTO", "LINEAR") in the top-right corner of `plot`, or just
// left of the toolbar while that covers the corner. `flipped`: the view's y
// grows downwards. Returns where it was drawn (for clicks), or NSZeroRect
// when the plot is too small for it.
inline NSRect drawCornerTag(NSString* label, NSRect plot, NSColor* text, NSColor* panel, NSRect toolbar = NSZeroRect,
                            bool flipped = false) {
    NSDictionary* attrs = @{
        NSFontAttributeName: [NSFont systemFontOfSize:9.0 weight:NSFontWeightSemibold],
        NSForegroundColorAttributeName: text,
        NSKernAttributeName: @0.6,
    };
    const NSSize size = [label sizeWithAttributes:attrs];
    const CGFloat padX = 4.0, padY = 1.0, inset = 6.0;
    const CGFloat w = std::ceil(size.width + 2.0 * padX), h = std::ceil(size.height + 2.0 * padY);
    const CGFloat top = flipped ? std::round(NSMinY(plot) + inset) : std::round(NSMaxY(plot) - inset - h);
    NSRect box = NSMakeRect(std::round(NSMaxX(plot) - inset - w), top, w, h);
    const CGFloat gap = 6.0;
    if (!NSIsEmptyRect(toolbar) && NSIntersectsRect(NSInsetRect(box, -gap, -gap), toolbar)) {
        box.origin.x = std::round(NSMinX(toolbar) - gap - box.size.width);
        const CGFloat centred = std::round(NSMidY(toolbar) - box.size.height / 2.0);
        box.origin.y = flipped ? std::max(centred, top) : std::min(centred, top);
    }
    // Too small a plot: leave it out.
    if (box.origin.x < NSMinX(plot) + inset) return NSZeroRect;
    if (flipped ? NSMaxY(box) > NSMaxY(plot) - inset : box.origin.y < NSMinY(plot) + inset) return NSZeroRect;
    NSBezierPath* pill = [NSBezierPath bezierPathWithRoundedRect:box xRadius:3.0 yRadius:3.0];
    [[panel colorWithAlphaComponent:0.75] setFill];
    [pill fill];
    [[text colorWithAlphaComponent:0.5] setStroke];
    pill.lineWidth = 1.0;
    [[NSBezierPath bezierPathWithRoundedRect:NSInsetRect(box, 0.5, 0.5) xRadius:2.5 yRadius:2.5] stroke];
    [label drawAtPoint:NSMakePoint(NSMinX(box) + padX, NSMinY(box) + padY) withAttributes:attrs];
    return box;
}

inline void drawAutoTag(NSRect plot, NSColor* text, NSColor* panel, NSRect toolbar = NSZeroRect) {
    drawCornerTag(@"AUTO", plot, text, panel, toolbar);
}

} // namespace kathos::ui
