//
//  AutoTag.h
//  kathos-render
//
//  "AUTO" in the top-right corner of a plot while auto gain moves its dB
//  scale (Kathos Analyzer, Kathos Spectrogram): small, in the label colour, on a
//  backing of the panel colour so it stays readable over the picture.
//  Objective-C++ only.
//

#pragma once

#import <Cocoa/Cocoa.h>

#include <cmath>

namespace kathos::ui {

inline void drawAutoTag(NSRect plot, NSColor* text, NSColor* panel) {
    NSDictionary* attrs = @{
        NSFontAttributeName: [NSFont systemFontOfSize:9.0 weight:NSFontWeightSemibold],
        NSForegroundColorAttributeName: text,
        NSKernAttributeName: @0.6,
    };
    NSString* label = @"AUTO";
    const NSSize size = [label sizeWithAttributes:attrs];
    const CGFloat padX = 4.0, padY = 1.0, inset = 6.0;
    const NSRect box = NSMakeRect(std::round(NSMaxX(plot) - inset - size.width - 2.0 * padX),
                                  std::round(NSMaxY(plot) - inset - size.height - 2.0 * padY),
                                  std::ceil(size.width + 2.0 * padX), std::ceil(size.height + 2.0 * padY));
    // Too small a plot: leave it out.
    if (box.origin.x < NSMinX(plot) + inset || box.origin.y < NSMinY(plot) + inset) return;
    NSBezierPath* pill = [NSBezierPath bezierPathWithRoundedRect:box xRadius:3.0 yRadius:3.0];
    [[panel colorWithAlphaComponent:0.75] setFill];
    [pill fill];
    [[text colorWithAlphaComponent:0.5] setStroke];
    pill.lineWidth = 1.0;
    [[NSBezierPath bezierPathWithRoundedRect:NSInsetRect(box, 0.5, 0.5) xRadius:2.5 yRadius:2.5] stroke];
    [label drawAtPoint:NSMakePoint(NSMinX(box) + padX, NSMinY(box) + padY) withAttributes:attrs];
}

} // namespace kathos::ui
