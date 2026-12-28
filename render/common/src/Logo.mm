//
//  Logo.mm
//  kathos-render
//

#import "kathos/render/Logo.h"

#import "kathos/render/ThemeColor.h"

#include <algorithm>
#include <cmath>

namespace kathos::ui {

namespace {

struct Outline {
    CGPathRef path = nullptr;
    CGSize size = CGSizeZero;
};

Outline outlineOf(LogoKind kind) {
    using Kind = LogoOutline::Segment::Kind;
    const LogoOutline& logo = logoOutline(kind);
    CGMutablePathRef path = CGPathCreateMutable();
    for (const auto& s : logo.segments) {
        switch (s.kind) {
            case Kind::Move: CGPathMoveToPoint(path, nullptr, s.p.x, s.p.y); break;
            case Kind::Line: CGPathAddLineToPoint(path, nullptr, s.p.x, s.p.y); break;
            case Kind::Curve:
                CGPathAddCurveToPoint(path, nullptr, s.control1.x, s.control1.y, s.control2.x, s.control2.y, s.p.x, s.p.y);
                break;
            case Kind::Close: CGPathCloseSubpath(path); break;
        }
    }
    return {path, CGSizeMake(logo.size.w, logo.size.h)};
}

const Outline& outline(LogoKind kind) {
    static const Outline lockup = outlineOf(LogoKind::Lockup);
    static const Outline mark = outlineOf(LogoKind::Mark);
    return kind == LogoKind::Lockup ? lockup : mark;
}

// Fill the logo into `rect` of a context whose y axis points up.
void fillLogo(CGContextRef ctx, LogoKind kind, CGRect rect, NSColor* color) {
    const Outline& logo = outline(kind);
    if (!logo.path || logo.size.width <= 0 || logo.size.height <= 0) return;
    const CGFloat scale = std::min(rect.size.width / logo.size.width, rect.size.height / logo.size.height);
    CGContextSaveGState(ctx);
    // SVG y runs down: flip around the drawing rect.
    CGContextTranslateCTM(ctx, rect.origin.x, rect.origin.y + (rect.size.height + logo.size.height * scale) / 2.0);
    CGContextScaleCTM(ctx, scale, -scale);
    CGContextAddPath(ctx, logo.path);
    CGContextSetFillColorWithColor(ctx, color.CGColor);
    CGContextFillPath(ctx);
    CGContextRestoreGState(ctx);
}

} // namespace

NSImage* logoImage(LogoKind kind, CGFloat height, NSColor* color) {
    const CGSize size = outline(kind).size;
    const CGFloat width = size.height > 0 ? height * size.width / size.height : height;
    NSColor* fill = [color copy];
    return [NSImage imageWithSize:NSMakeSize(width, height)
                          flipped:NO
                   drawingHandler:^BOOL(NSRect rect) {
                       fillLogo(NSGraphicsContext.currentContext.CGContext, kind, rect, fill);
                       return YES;
                   }];
}

} // namespace kathos::ui

@implementation KathosLogoView {
    kathos::ui::LogoKind _kind;
}

- (instancetype)initWithKind:(kathos::ui::LogoKind)kind {
    self = [super initWithFrame:NSZeroRect];
    if (self) {
        _kind = kind;
        _lightColor = 0xFF1B8A3A;
        _darkColor = 0xFF4CFF7C;   // the brand's phosphor green
    }
    return self;
}

- (void)setLightColor:(uint32_t)lightColor {
    _lightColor = lightColor;
    [self setNeedsDisplay:YES];
}

- (void)setDarkColor:(uint32_t)darkColor {
    _darkColor = darkColor;
    [self setNeedsDisplay:YES];
}

- (CGFloat)widthForHeight:(CGFloat)height { return kathos::ui::logoWidth(_kind, height); }

- (BOOL)isDark {
    NSAppearanceName match = [self.effectiveAppearance
        bestMatchFromAppearancesWithNames:@[NSAppearanceNameAqua, NSAppearanceNameDarkAqua]];
    return [match isEqualToString:NSAppearanceNameDarkAqua];
}

- (void)drawRect:(NSRect)dirtyRect {
    const uint32_t argb = [self isDark] ? _darkColor : _lightColor;
    // Left-aligned at full height; the frame is sized with widthForHeight:.
    kathos::ui::fillLogo(NSGraphicsContext.currentContext.CGContext, _kind, self.bounds,
                      kathos::ui::colorFromARGB(argb));
}

- (void)viewDidChangeEffectiveAppearance {
    [super viewDidChangeEffectiveAppearance];
    [self setNeedsDisplay:YES];
}

- (void)resetCursorRects {
    if (self.onClick) [self addCursorRect:self.bounds cursor:NSCursor.pointingHandCursor];
}

- (void)mouseDown:(NSEvent *)event {
    if (self.onClick) self.onClick();
}

- (BOOL)acceptsFirstMouse:(NSEvent *)event { return YES; }

@end
