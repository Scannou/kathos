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

NSFont* nsFont(const Font& font) {
    // Kept once made: AppKit looks these fonts up afresh on every call. Only
    // the main thread draws.
    static std::map<std::tuple<double, Weight, bool>, NSFont*> fonts;
    const auto key = std::make_tuple(font.size, font.weight, font.tabularDigits);
    const auto found = fonts.find(key);
    if (found != fonts.end()) return found->second;
    if (fonts.size() >= 64) fonts.clear();   // some sizes follow the view's while it is resized
    const NSFontWeight weight = font.weight == Weight::Semibold ? NSFontWeightSemibold : NSFontWeightRegular;
    NSFont* made = font.tabularDigits ? [NSFont monospacedDigitSystemFontOfSize:font.size weight:weight]
                                      : [NSFont systemFontOfSize:font.size weight:weight];
    fonts.emplace(key, made);
    return made;
}

void setStroke(CGContextRef ctx, const Stroke& s) {
    CGContextSetStrokeColorWithColor(ctx, nsColor(s.colour).CGColor);
    CGContextSetLineWidth(ctx, s.width);
    CGContextSetLineCap(ctx, s.cap == Cap::Round ? kCGLineCapRound : kCGLineCapButt);
    CGContextSetLineJoin(ctx, s.join == Join::Round ? kCGLineJoinRound : kCGLineJoinMiter);
}

} // namespace

void Canvas::clear(const Rect& rect, Colour colour) {
    CGContextRef ctx = cg(_context);
    CGContextSaveGState(ctx);
    CGContextSetBlendMode(ctx, kCGBlendModeCopy);
    CGContextSetFillColorWithColor(ctx, nsColor(colour).CGColor);
    CGContextFillRect(ctx, CGRectMake(rect.x, rect.y, rect.w, rect.h));
    CGContextRestoreGState(ctx);
}

void Canvas::moveTo(Point p) { CGContextMoveToPoint(cg(_context), p.x, p.y); }
void Canvas::lineTo(Point p) { CGContextAddLineToPoint(cg(_context), p.x, p.y); }
void Canvas::closePath() { CGContextClosePath(cg(_context)); }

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

Size Canvas::textSize(const std::string& text, const Font& font) {
    const NSSize size = [@(text.c_str()) sizeWithAttributes:@{NSFontAttributeName: nsFont(font)}];
    return {size.width, size.height};
}

void Canvas::drawText(const std::string& text, Point topLeft, const Font& font, Colour colour) {
    [@(text.c_str()) drawAtPoint:NSMakePoint(topLeft.x, topLeft.y)
                  withAttributes:@{NSFontAttributeName: nsFont(font), NSForegroundColorAttributeName: nsColor(colour)}];
}

} // namespace kathos::ui
