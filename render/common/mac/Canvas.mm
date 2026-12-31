//
//  Canvas.mm
//  kathos-render
//
//  Canvas on the Mac: Core Graphics, and AppKit for the text.
//

#include "kathos/render/Canvas.h"

#import "kathos/render/ThemeColor.h"

#include "kathos/render/TextKey.h"

#include <kathos/core/RecentCache.h>

#import <CoreText/CoreText.h>

#include <algorithm>
#include <cmath>
#include <map>
#include <tuple>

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

const SystemColour& systemColour(const Colour& c) {
    static std::map<std::tuple<double, double, double, double>, SystemColour> colours;
    const auto key = std::make_tuple(c.r, c.g, c.b, c.a);
    const auto found = colours.find(key);
    if (found != colours.end()) return found->second;
    if (colours.size() >= kMaxKept) colours.clear();
    NSColor* color = nsColor(c);
    return colours.emplace(key, SystemColour{color, (__bridge id)color.CGColor}).first->second;
}

NSColor* keptColor(const Colour& c) { return systemColour(c).ns; }
// For use at once: the next colour can drop it.
CGColorRef cgColor(const Colour& c) { return (__bridge CGColorRef)systemColour(c).cg; }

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
    static std::map<std::tuple<double, Weight, bool, bool>, NSFont*> fonts;
    const auto key = std::make_tuple(font.size, font.weight, font.tabularDigits, font.monospaced);
    const auto found = fonts.find(key);
    if (found != fonts.end()) return found->second;
    if (fonts.size() >= kMaxKept) fonts.clear();
    const NSFontWeight weight = nsWeight(font.weight);
    NSFont* made = font.monospaced      ? [NSFont monospacedSystemFontOfSize:font.size weight:weight]
                   : font.tabularDigits ? [NSFont monospacedDigitSystemFontOfSize:font.size weight:weight]
                                        : [NSFont systemFontOfSize:font.size weight:weight];
    fonts.emplace(key, made);
    return made;
}

// `colour` null: for measuring.
NSMutableDictionary* attributes(const Font& font, const Colour* colour) {
    NSMutableDictionary* attrs = [NSMutableDictionary dictionaryWithObject:nsFont(font) forKey:NSFontAttributeName];
    if (colour) attrs[NSForegroundColorAttributeName] = keptColor(*colour);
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

// A text laid out, which takes longer than drawing it: most are the same from
// one frame to the next.
struct KeptLine {
    NSSize size{};          // as AppKit measures it
    double ascent = 0.0;    // from the top to the baseline, where AppKit puts it
    id line = nil;          // a CTLineRef; nil: `text` is for AppKit to draw
    NSAttributedString* text = nil;
};

id lineOf(NSAttributedString* text) {
    return CFBridgingRelease(CTLineCreateWithAttributedString((__bridge CFAttributedStringRef)text));
}

// AppKit has the baseline a whole number of points below the top.
double ascentOf(const Font& font) { return std::round(nsFont(font).ascender); }

// Drawn in the context's fill colour.
const KeptLine& keptLine(const std::string& text, const Font& font) {
    static RecentCache<TextKey, KeptLine, TextKeyHash> lines(kRecentTexts);
    return lines.get({text, font}, [&] {
        NSString* string = @(text.c_str());
        NSMutableDictionary* attrs = attributes(font, nullptr);
        KeptLine kept;
        kept.size = [string sizeWithAttributes:attrs];
        kept.ascent = ascentOf(font);
        attrs[(__bridge NSString*)kCTForegroundColorFromContextAttributeName] = @YES;
        kept.line = lineOf([[NSAttributedString alloc] initWithString:string attributes:attrs]);
        return kept;
    });
}

struct RunsHash {
    size_t operator()(const std::vector<TextRun>& runs) const {
        size_t hash = runs.size();
        for (const TextRun& run : runs) mixHash(hash, TextKeyHash()({run.text, run.font}));
        return hash;
    }
};

// Several pieces, in their own colours.
const KeptLine& keptLine(const std::vector<TextRun>& runs) {
    static RecentCache<std::vector<TextRun>, KeptLine, RunsHash> lines(kRecentTexts);
    return lines.get(runs, [&] {
        KeptLine kept;
        kept.text = attributed(runs);
        kept.size = kept.text.size;
        if (std::all_of(runs.begin(), runs.end(), [](const TextRun& run) { return run.raise == 0.0; })) {
            for (const TextRun& run : runs) kept.ascent = std::max(kept.ascent, ascentOf(run.font));
            kept.line = lineOf(kept.text);
        }
        return kept;
    });
}

void drawLine(CGContextRef ctx, const KeptLine& kept, Point corner) {
    const bool down = NSGraphicsContext.currentContext.isFlipped;
    CGContextSetTextMatrix(ctx, down ? CGAffineTransformMakeScale(1.0, -1.0) : CGAffineTransformIdentity);
    CGContextSetTextPosition(ctx, corner.x, down ? corner.y + kept.ascent : corner.y + kept.size.height - kept.ascent);
    CTLineDraw((__bridge CTLineRef)kept.line, ctx);
}

// Calls draw(gradient) with a gradient through the stops.
template <class Draw>
void withGradient(const GradientStop* stops, size_t count, Draw&& draw) {
    std::vector<CGFloat> components, places;
    components.reserve(count * 4);
    places.reserve(count);
    for (size_t i = 0; i < count; ++i) {
        const Colour& c = stops[i].colour;
        components.insert(components.end(), {c.r, c.g, c.b, c.a});
        places.push_back(stops[i].at);
    }
    CGColorSpaceRef space = createThemeColorSpace();
    CGGradientRef gradient = CGGradientCreateWithColorComponents(space, components.data(), places.data(), count);
    if (gradient) draw(gradient);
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
void Canvas::curveTo(Point control1, Point control2, Point p) {
    CGContextAddCurveToPoint(cg(_context), control1.x, control1.y, control2.x, control2.y, p.x, p.y);
}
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
void Canvas::clip(const Rect* rects, size_t count) {
    std::vector<CGRect> all(count);
    std::transform(rects, rects + count, all.begin(), [](const Rect& r) { return cg(r); });
    CGContextClipToRects(cg(_context), all.data(), count);
}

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

void Canvas::linearGradient(Point from, Point to, const std::vector<GradientStop>& stops) {
    withGradient(stops.data(), stops.size(), [&](CGGradientRef gradient) {
        CGContextDrawLinearGradient(cg(_context), gradient, CGPointMake(from.x, from.y), CGPointMake(to.x, to.y), 0);
    });
}

void Canvas::linearGradient(Point from, Point to, Colour first, Colour second) {
    linearGradient(from, to, {{0.0, first}, {1.0, second}});
}

void Canvas::radialGradient(Point centre, double radius, Colour inner, Colour outer) {
    const GradientStop stops[] = {{0.0, inner}, {1.0, outer}};
    withGradient(stops, 2, [&](CGGradientRef gradient) {
        const CGPoint c = CGPointMake(centre.x, centre.y);
        CGContextDrawRadialGradient(cg(_context), gradient, c, 0, c, radius, kCGGradientDrawsAfterEndLocation);
    });
}

FontHeight Canvas::fontHeight(const Font& font) {
    NSFont* f = nsFont(font);
    return {f.ascender, -f.descender};
}

Size Canvas::textSize(const std::string& text, const Font& font) {
    const NSSize& size = keptLine(text, font).size;
    return {size.width, size.height};
}

void Canvas::drawText(const std::string& text, Point corner, const Font& font, Colour colour) {
    CGContextSetFillColorWithColor(cg(_context), cgColor(colour));
    drawLine(cg(_context), keptLine(text, font), corner);
}

Size Canvas::textSize(const std::vector<TextRun>& runs) {
    const NSSize& size = keptLine(runs).size;
    return {size.width, size.height};
}

void Canvas::drawText(const std::vector<TextRun>& runs, Point corner) {
    const KeptLine& kept = keptLine(runs);
    if (kept.line) drawLine(cg(_context), kept, corner);
    else [kept.text drawAtPoint:NSMakePoint(corner.x, corner.y)];
}

} // namespace kathos::ui
