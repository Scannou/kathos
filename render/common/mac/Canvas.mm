//
//  Canvas.mm
//  kathos-render
//
//  Canvas on the Mac: Core Graphics, and AppKit for the text.
//

#include "kathos/render/Canvas.h"

#import "kathos/render/ThemeColor.h"

#include <map>
#include <tuple>

namespace kathos::ui {

namespace {

CGContextRef cg(void* context) { return static_cast<CGContextRef>(context); }

NSColor* nsColor(Colour c) {
    NSColor* color = colorFromARGB(c.argb);
    return c.alpha < 1.0 ? [color colorWithAlphaComponent:color.alphaComponent * c.alpha] : color;
}

CGRect cg(const Rect& r) { return CGRectMake(r.x, r.y, r.w, r.h); }

NSFontWeight nsWeight(Weight weight) {
    switch (weight) {
        case Weight::Medium: return NSFontWeightMedium;
        case Weight::Semibold: return NSFontWeightSemibold;
        case Weight::Bold: return NSFontWeightBold;
        case Weight::Regular: break;
    }
    return NSFontWeightRegular;
}

NSFont* nsFont(const Font& font) {
    // Kept once made: AppKit looks these fonts up afresh on every call. Only
    // the main thread draws.
    static std::map<std::tuple<double, Weight, bool>, NSFont*> fonts;
    const auto key = std::make_tuple(font.size, font.weight, font.tabularDigits);
    const auto found = fonts.find(key);
    if (found != fonts.end()) return found->second;
    if (fonts.size() >= 64) fonts.clear();   // some sizes follow the view's while it is resized
    const NSFontWeight weight = nsWeight(font.weight);
    NSFont* made = font.tabularDigits ? [NSFont monospacedDigitSystemFontOfSize:font.size weight:weight]
                                      : [NSFont systemFontOfSize:font.size weight:weight];
    fonts.emplace(key, made);
    return made;
}

// `colour` null: for measuring.
NSMutableDictionary* attributes(const Font& font, const Colour* colour) {
    NSMutableDictionary* attrs = [NSMutableDictionary dictionaryWithObject:nsFont(font) forKey:NSFontAttributeName];
    if (colour) attrs[NSForegroundColorAttributeName] = nsColor(*colour);
    // Not when zero, which would turn the font's own kerning off.
    if (font.tracking != 0.0) attrs[NSKernAttributeName] = @(font.tracking);
    return attrs;
}

NSAttributedString* attributed(const std::vector<TextRun>& runs) {
    NSMutableAttributedString* text = [[NSMutableAttributedString alloc] init];
    for (const TextRun& run : runs) {
        NSMutableDictionary* attrs = attributes(run.font, &run.colour);
        if (run.raise != 0.0) attrs[NSBaselineOffsetAttributeName] = @(run.raise);
        [text appendAttributedString:[[NSAttributedString alloc] initWithString:@(run.text.c_str()) attributes:attrs]];
    }
    return text;
}

// Calls draw(gradient) with a gradient between two theme colours.
template <class Draw>
void withGradient(Colour first, Colour second, Draw&& draw) {
    CGColorSpaceRef space = createThemeColorSpace();
    NSArray* colours = @[(__bridge id)nsColor(first).CGColor, (__bridge id)nsColor(second).CGColor];
    const CGFloat places[2] = {0.0, 1.0};
    CGGradientRef gradient = CGGradientCreateWithColors(space, (__bridge CFArrayRef)colours, places);
    draw(gradient);
    CGGradientRelease(gradient);
    CGColorSpaceRelease(space);
}

void setStroke(CGContextRef ctx, const Stroke& s) {
    CGContextSetStrokeColorWithColor(ctx, nsColor(s.colour).CGColor);
    CGContextSetLineWidth(ctx, s.width);
    CGContextSetLineCap(ctx, s.cap == Cap::Round ? kCGLineCapRound : kCGLineCapButt);
    CGContextSetLineJoin(ctx, s.join == Join::Round ? kCGLineJoinRound : kCGLineJoinMiter);
    const CGFloat dash[] = {s.dash, s.gap};
    CGContextSetLineDash(ctx, 0, dash, s.dash > 0.0 ? 2 : 0);
}

} // namespace

void Canvas::save() { CGContextSaveGState(cg(_context)); }
void Canvas::restore() { CGContextRestoreGState(cg(_context)); }

void Canvas::setShadow(const Shadow& shadow) {
    CGContextSetShadowWithColor(cg(_context), CGSizeMake(shadow.right, shadow.up), shadow.blur,
                                nsColor(shadow.colour).CGColor);
}

void Canvas::clear(const Rect& rect, Colour colour) {
    CGContextRef ctx = cg(_context);
    CGContextSaveGState(ctx);
    CGContextSetBlendMode(ctx, kCGBlendModeCopy);
    CGContextSetFillColorWithColor(ctx, nsColor(colour).CGColor);
    CGContextFillRect(ctx, cg(rect));
    CGContextRestoreGState(ctx);
}

void Canvas::fillRects(const Rect* rects, size_t count, Colour colour) {
    CGContextSetFillColorWithColor(cg(_context), nsColor(colour).CGColor);
    for (size_t i = 0; i < count; ++i) {
        if (!rects[i].empty()) CGContextFillRect(cg(_context), cg(rects[i]));
    }
}

void Canvas::fillEllipse(const Rect& bounds, Colour colour) {
    CGContextSetFillColorWithColor(cg(_context), nsColor(colour).CGColor);
    CGContextFillEllipseInRect(cg(_context), cg(bounds));
}

void Canvas::moveTo(Point p) { CGContextMoveToPoint(cg(_context), p.x, p.y); }
void Canvas::lineTo(Point p) { CGContextAddLineToPoint(cg(_context), p.x, p.y); }
void Canvas::closePath() { CGContextClosePath(cg(_context)); }

void Canvas::addRoundedRect(const Rect& rect, double radius) {
    CGPathRef path = CGPathCreateWithRoundedRect(cg(rect), radius, radius, nullptr);
    CGContextAddPath(cg(_context), path);
    CGPathRelease(path);
}

void Canvas::addArc(Point centre, double radius, double from, double to) {
    // Core Graphics names the direction as with y upwards.
    CGContextAddArc(cg(_context), centre.x, centre.y, radius, from, to, 0);
}

void Canvas::clip() { CGContextClip(cg(_context)); }
void Canvas::clip(const Rect& rect) { CGContextClipToRect(cg(_context), cg(rect)); }

void Canvas::fill(Colour colour) {
    CGContextSetFillColorWithColor(cg(_context), nsColor(colour).CGColor);
    CGContextFillPath(cg(_context));
}

void Canvas::stroke(const Stroke& stroke) {
    setStroke(cg(_context), stroke);
    CGContextStrokePath(cg(_context));
}

void Canvas::fillAndStroke(Colour fill, const Stroke& stroke) {
    CGContextSetFillColorWithColor(cg(_context), nsColor(fill).CGColor);
    setStroke(cg(_context), stroke);
    CGContextDrawPath(cg(_context), kCGPathFillStroke);
}

void Canvas::strokeCircle(Point centre, double radius, const Stroke& stroke) {
    setStroke(cg(_context), stroke);
    CGContextStrokeEllipseInRect(cg(_context),
                                 CGRectMake(centre.x - radius, centre.y - radius, 2 * radius, 2 * radius));
}

void Canvas::linearGradient(Point from, Point to, Colour first, Colour second) {
    withGradient(first, second, [&](CGGradientRef gradient) {
        CGContextDrawLinearGradient(cg(_context), gradient, CGPointMake(from.x, from.y), CGPointMake(to.x, to.y), 0);
    });
}

void Canvas::radialGradient(Point centre, double radius, Colour inner, Colour outer) {
    withGradient(inner, outer, [&](CGGradientRef gradient) {
        const CGPoint c = CGPointMake(centre.x, centre.y);
        CGContextDrawRadialGradient(cg(_context), gradient, c, 0, c, radius, kCGGradientDrawsAfterEndLocation);
    });
}

FontHeight Canvas::fontHeight(const Font& font) {
    NSFont* f = nsFont(font);
    return {f.ascender, -f.descender};
}

Size Canvas::textSize(const std::string& text, const Font& font) {
    const NSSize size = [@(text.c_str()) sizeWithAttributes:attributes(font, nullptr)];
    return {size.width, size.height};
}

void Canvas::drawText(const std::string& text, Point topLeft, const Font& font, Colour colour) {
    [@(text.c_str()) drawAtPoint:NSMakePoint(topLeft.x, topLeft.y) withAttributes:attributes(font, &colour)];
}

Size Canvas::textSize(const std::vector<TextRun>& runs) {
    const NSSize size = attributed(runs).size;
    return {size.width, size.height};
}

void Canvas::drawText(const std::vector<TextRun>& runs, Point topLeft) {
    [attributed(runs) drawAtPoint:NSMakePoint(topLeft.x, topLeft.y)];
}

} // namespace kathos::ui
