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
#include <utility>

namespace kathos::ui {

namespace {

CGContextRef cg(void* context) { return static_cast<CGContextRef>(context); }

// Colours and fonts are kept once made, as making them took much of a frame.
// Only the main thread draws. Some alphas follow the levels and some font sizes
// the view's: when there are too many, all are dropped and made again.
constexpr size_t kMaxKept = 128;

struct SystemColour {
    NSColor* ns;
    id cg;   // the same as a CGColorRef
};

const SystemColour& systemColour(Colour c) {
    static std::map<std::pair<uint32_t, double>, SystemColour> colours;
    const auto key = std::make_pair(c.argb, c.alpha);
    const auto found = colours.find(key);
    if (found != colours.end()) return found->second;
    if (colours.size() >= kMaxKept) colours.clear();
    NSColor* color = colorFromARGB(c.argb);
    if (c.alpha < 1.0) color = [color colorWithAlphaComponent:color.alphaComponent * c.alpha];
    return colours.emplace(key, SystemColour{color, (__bridge id)color.CGColor}).first->second;
}

NSColor* nsColor(Colour c) { return systemColour(c).ns; }
// For use at once: the next colour can drop it.
CGColorRef cgColor(Colour c) { return (__bridge CGColorRef)systemColour(c).cg; }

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
    static std::map<std::tuple<double, Weight, bool>, NSFont*> fonts;
    const auto key = std::make_tuple(font.size, font.weight, font.tabularDigits);
    const auto found = fonts.find(key);
    if (found != fonts.end()) return found->second;
    if (fonts.size() >= kMaxKept) fonts.clear();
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
    const id from = (__bridge id)cgColor(first), to = (__bridge id)cgColor(second);
    NSArray* colours = @[from, to];
    const CGFloat places[2] = {0.0, 1.0};
    CGGradientRef gradient = CGGradientCreateWithColors(space, (__bridge CFArrayRef)colours, places);
    draw(gradient);
    CGGradientRelease(gradient);
    CGColorSpaceRelease(space);
}

void setStroke(CGContextRef ctx, const Stroke& s) {
    CGContextSetStrokeColorWithColor(ctx, cgColor(s.colour));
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
                                cgColor(shadow.colour));
}

void Canvas::clear(const Rect& rect, Colour colour) {
    CGContextRef ctx = cg(_context);
    CGContextSaveGState(ctx);
    CGContextSetBlendMode(ctx, kCGBlendModeCopy);
    CGContextSetFillColorWithColor(ctx, cgColor(colour));
    CGContextFillRect(ctx, cg(rect));
    CGContextRestoreGState(ctx);
}

void Canvas::fillRects(const Rect* rects, size_t count, Colour colour) {
    CGContextSetFillColorWithColor(cg(_context), cgColor(colour));
    for (size_t i = 0; i < count; ++i) {
        if (!rects[i].empty()) CGContextFillRect(cg(_context), cg(rects[i]));
    }
}

void Canvas::fillEllipse(const Rect& bounds, Colour colour) {
    CGContextSetFillColorWithColor(cg(_context), cgColor(colour));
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
    CGContextSetFillColorWithColor(cg(_context), cgColor(colour));
    CGContextFillPath(cg(_context));
}

void Canvas::stroke(const Stroke& stroke) {
    setStroke(cg(_context), stroke);
    CGContextStrokePath(cg(_context));
}

void Canvas::fillAndStroke(Colour fill, const Stroke& stroke) {
    CGContextSetFillColorWithColor(cg(_context), cgColor(fill));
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

void Canvas::drawText(const std::string& text, Point corner, const Font& font, Colour colour) {
    [@(text.c_str()) drawAtPoint:NSMakePoint(corner.x, corner.y) withAttributes:attributes(font, &colour)];
}

Size Canvas::textSize(const std::vector<TextRun>& runs) {
    const NSSize size = attributed(runs).size;
    return {size.width, size.height};
}

void Canvas::drawText(const std::vector<TextRun>& runs, Point corner) {
    [attributed(runs) drawAtPoint:NSMakePoint(corner.x, corner.y)];
}

} // namespace kathos::ui
