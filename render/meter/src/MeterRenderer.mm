//
//  MeterRenderer.mm
//  kathos-render (ported from foo_jl_levelmeter_mac MeterRenderer.mm)
//

#import "kathos/render/MeterRenderer.h"

#import "kathos/render/ThemeColor.h"

#include <kathos/meter/MeterScale.h>

#include <algorithm>
#include <cmath>
#include <map>
#include <utility>

using namespace kathos::meter_layout;

namespace kathos::meter {

namespace {

const double kPi = 3.14159265358979323846;

NSColor *color(uint32_t argb, CGFloat alphaScale = 1.0) {
    NSColor *c = kathos::ui::colorFromARGB(argb);
    return alphaScale == 1.0 ? c : [c colorWithAlphaComponent:c.alphaComponent * alphaScale];
}

CGColorRef cg(uint32_t argb, CGFloat alphaScale = 1.0) {
    return color(argb, alphaScale).CGColor;
}

CGRect toCG(const meter_layout::Rect &r) { return CGRectMake(r.x, r.y, r.w, r.h); }

// Text drawn centred / aligned in a box, shrinking the font to fit its width.
enum class Align { Left, Centre, Right };

void drawText(NSString *text, CGRect box, NSFont *font, NSColor *fg, Align align = Align::Centre) {
    if (box.size.width <= 0 || text.length == 0) return;
    NSDictionary *attrs = @{ NSFontAttributeName: font, NSForegroundColorAttributeName: fg };
    NSSize sz = [text sizeWithAttributes:attrs];
    if (sz.width > box.size.width && sz.width > 0) {
        const CGFloat size = std::max(6.0, font.pointSize * box.size.width / sz.width);
        NSFont *smaller = [NSFont fontWithDescriptor:font.fontDescriptor size:size];
        attrs = @{ NSFontAttributeName: smaller ? smaller : font, NSForegroundColorAttributeName: fg };
        sz = [text sizeWithAttributes:attrs];
    }
    CGFloat x = box.origin.x;
    if (align == Align::Centre) x += (box.size.width - sz.width) / 2.0;
    else if (align == Align::Right) x += box.size.width - sz.width;
    const CGFloat y = box.origin.y + (box.size.height - sz.height) / 2.0;
    [text drawAtPoint:NSMakePoint(x, y) withAttributes:attrs];
}

void fillRounded(CGContextRef ctx, CGRect r, CGFloat radius, CGColorRef c) {
    if (r.size.width <= 0 || r.size.height <= 0) return;
    radius = std::min({ radius, r.size.width / 2.0, r.size.height / 2.0 });
    CGPathRef p = CGPathCreateWithRoundedRect(r, radius, radius, NULL);
    CGContextSetFillColorWithColor(ctx, c);
    CGContextAddPath(ctx, p);
    CGContextFillPath(ctx);
    CGPathRelease(p);
}

#pragma mark - Text

// Numbers use the real minus sign (U+2212), as the scales do.
NSString *withMinus(NSString *s) { return [s stringByReplacingOccurrencesOfString:@"-" withString:@"−"]; }

// One decimal with an explicit sign above zero ("+0.1", "−2.9"); "–" for none.
NSString *formatSigned(double v, double floor = -99.0) {
    if (!std::isfinite(v) || v <= floor) return @"–";
    // Just over 0 dBFS still reads as over.
    if (std::fabs(v) < 0.05) return v > 0 ? @"+0.0" : @"0.0";
    return withMinus([NSString stringWithFormat:v > 0 ? @"+%.1f" : @"%.1f", v]);
}

NSString *formatLufs(double v) {
    if (!std::isfinite(v) || v <= -99.0) return @"–";
    if (std::fabs(v) < 0.05) return @"0.0";
    return withMinus([NSString stringWithFormat:@"%.1f", v]);
}

NSFont *systemFont(CGFloat size, NSFontWeight weight) {
    // Kept once made: AppKit looks this font up afresh on every call, which
    // took most of the time the live readings need. Only the main thread draws.
    static std::map<std::pair<CGFloat, NSFontWeight>, NSFont *> fonts;
    const auto key = std::make_pair(size, weight);
    const auto found = fonts.find(key);
    if (found != fonts.end()) return found->second;
    if (fonts.size() >= 64) fonts.clear();   // some sizes follow the view's while it is resized
    // Tabular figures so numbers do not jitter as they change.
    NSFont *font = [NSFont monospacedDigitSystemFontOfSize:size weight:weight];
    fonts.emplace(key, font);
    return font;
}

// Small caps-style label: tracked capitals.
NSDictionary *labelAttrs(CGFloat t, NSColor *fg, NSFontWeight weight = NSFontWeightSemibold, CGFloat tracking = 0.08) {
    NSFont *f = systemFont(9.0 * t, weight);
    return @{ NSFontAttributeName: f, NSForegroundColorAttributeName: fg, NSKernAttributeName: @(tracking * f.pointSize) };
}

// Draw `text` in `box` if it fits its width; returns whether it was drawn.
bool drawIfFits(NSAttributedString *text, CGRect box, Align align) {
    const NSSize sz = text.size;
    if (sz.width > box.size.width + 0.5 || box.size.width <= 0) return false;
    CGFloat x = box.origin.x;
    if (align == Align::Centre) x += (box.size.width - sz.width) / 2.0;
    else if (align == Align::Right) x += box.size.width - sz.width;
    [text drawAtPoint:NSMakePoint(x, box.origin.y + (box.size.height - sz.height) / 2.0)];
    return true;
}

// A group header: the longest of `choices` that fits. Each choice is a
// main part and an optional lighter detail after it.
void drawHeader(CGRect box, Align align, const DisplaySettings &s,
                std::initializer_list<std::pair<NSString *, NSString *>> choices) {
    const CGFloat t = s.textScale;
    NSColor *fg = color(s.palette.text, 0.6);
    for (const auto &c : choices) {
        NSMutableAttributedString *a = [[NSMutableAttributedString alloc] initWithString:c.first attributes:labelAttrs(t, fg)];
        if (c.second) {
            [a appendAttributedString:[[NSAttributedString alloc]
                initWithString:c.second attributes:labelAttrs(t, fg, NSFontWeightRegular, 0.02)]];
        }
        if (drawIfFits(a, box, align)) return;
    }
}

#pragma mark - Bars

struct Zones {
    double warnPos, overPos;   // 0..1 along the bar
    uint32_t safe, warn, over;
};

// The part of `bar` from position a to b (0 = floor end, 1 = top end).
CGRect slice(CGRect bar, bool vertical, double a, double b) {
    a = std::max(0.0, std::min(1.0, a));
    b = std::max(0.0, std::min(1.0, b));
    if (b <= a) return CGRectNull;
    if (vertical) {
        const CGFloat len = bar.size.height;
        return CGRectMake(bar.origin.x, CGRectGetMaxY(bar) - b * len, bar.size.width, (b - a) * len);
    }
    const CGFloat len = bar.size.width;
    return CGRectMake(bar.origin.x + a * len, bar.origin.y, (b - a) * len, bar.size.height);
}

// Fill positions a..b of the bar in zone colours.
void fillZones(CGContextRef ctx, CGRect bar, bool vertical, double a, double b, const Zones &z) {
    const double edges[4] = { 0.0, z.warnPos, z.overPos, 1.0 };
    const uint32_t colors[3] = { z.safe, z.warn, z.over };
    for (int i = 0; i < 3; ++i) {
        const double lo = std::max(a, edges[i]), hi = std::min(b, edges[i + 1]);
        if (hi <= lo) continue;
        CGRect r = slice(bar, vertical, lo, hi);
        if (CGRectIsNull(r)) continue;
        CGContextSetFillColorWithColor(ctx, cg(colors[i]));
        CGContextFillRect(ctx, r);
    }
}

// Thin line across the bar at `pos`.
void drawMarker(CGContextRef ctx, CGRect bar, bool vertical, double pos, CGFloat thickness, CGColorRef c) {
    pos = std::max(0.0, std::min(1.0, pos));
    CGRect r;
    if (vertical) {
        const CGFloat y = CGRectGetMaxY(bar) - pos * bar.size.height;
        r = CGRectMake(bar.origin.x, std::min(CGRectGetMaxY(bar) - thickness, std::max(bar.origin.y, y - thickness / 2.0)),
                       bar.size.width, thickness);
    } else {
        const CGFloat x = bar.origin.x + pos * bar.size.width;
        r = CGRectMake(std::min(CGRectGetMaxX(bar) - thickness, std::max(bar.origin.x, x - thickness / 2.0)),
                       bar.origin.y, thickness, bar.size.height);
    }
    CGContextSetFillColorWithColor(ctx, c);
    CGContextFillRect(ctx, r);
}

// LED look: background-coloured gaps across the lit part of the bar
// (5 on / 2 off along a horizontal bar, 3 / 2 up a vertical one); the empty
// track stays flat.
void drawSegmentGaps(CGContextRef ctx, CGRect bar, bool vertical, double upTo, CGColorRef bg) {
    if (upTo <= 0) return;
    const CGRect lit = slice(bar, vertical, 0.0, upTo);
    if (CGRectIsNull(lit)) return;
    CGContextSetFillColorWithColor(ctx, bg);
    const CGFloat gap = 2.0;
    if (vertical) {
        const CGFloat period = 5.0;
        for (CGFloat y = CGRectGetMaxY(bar) - period; y > lit.origin.y - gap; y -= period) {
            CGContextFillRect(ctx, CGRectIntersection(lit, CGRectMake(bar.origin.x, y, bar.size.width, gap)));
        }
    } else {
        const CGFloat period = 7.0;
        for (CGFloat x = bar.origin.x + period - gap; x < CGRectGetMaxX(lit); x += period) {
            CGContextFillRect(ctx, CGRectIntersection(lit, CGRectMake(x, bar.origin.y, gap, bar.size.height)));
        }
    }
}

// Positions (0..1) of what one bar shows.
struct BarPositions {
    double solid;      // main fill: RMS, or the loudness
    double light;      // thin bar behind it: the peak; <= solid for none
    double hold;       // white marker; 0 for none
    double headroom;   // tint from here to the end (the overs above 0 dBFS); >= 1 for none
};

void drawBar(CGContextRef ctx, CGRect bar, bool vertical, const BarPositions &v, const Zones &z,
             const DisplaySettings &s) {
    const Palette &p = s.palette;
    CGContextSaveGState(ctx);
    CGPathRef clip = CGPathCreateWithRoundedRect(bar, 2.0, 2.0, NULL);
    CGContextAddPath(ctx, clip);
    CGContextClip(ctx);
    CGPathRelease(clip);

    CGContextSetFillColorWithColor(ctx, cg(p.text, p.dark ? 0.05 : 0.08));
    CGContextFillRect(ctx, bar);
    if (v.headroom < 1.0) {
        CGContextSetFillColorWithColor(ctx, cg(p.over, 0.16));
        CGContextFillRect(ctx, slice(bar, vertical, v.headroom, 1.0));
    }
    // Peak: a thin bar (about 36% of the thickness) behind the RMS.
    const CGRect column = vertical ? CGRectInset(bar, std::floor(bar.size.width * 0.32), 0)
                                   : CGRectInset(bar, 0, std::floor(bar.size.height * 0.32));
    if (v.light > v.solid) fillZones(ctx, column, vertical, 0.0, v.light, z);
    if (v.solid > 0) fillZones(ctx, bar, vertical, 0.0, v.solid, z);
    if (s.segments) {
        CGColorRef bg = cg(p.background | 0xFF000000u);
        drawSegmentGaps(ctx, bar, vertical, v.solid, bg);
        if (v.light > v.solid) drawSegmentGaps(ctx, column, vertical, v.light, bg);
    }
    if (v.hold > 0) drawMarker(ctx, bar, vertical, v.hold, 2.0, cg(p.text));
    CGContextRestoreGState(ctx);
}

#pragma mark - Scales

void drawScaleTicks(CGContextRef ctx, CGRect area, bool vertical, const BarScale &scale,
                    const DisplaySettings &s, bool bothSides) {
    const CGFloat ts = s.textScale;
    NSFont *font = systemFont(9.0 * ts, NSFontWeightRegular);
    NSColor *fg = color(s.palette.text, 0.6);
    const double length = vertical ? area.size.height : area.size.width;
    const double labelPx = (vertical ? 12.0 : 26.0) * ts;
    CGContextSetFillColorWithColor(ctx, cg(s.palette.text, 0.3));
    // End labels are pulled inside the scale; skip any that would then
    // overlap the label drawn before them.
    CGRect lastLabel = CGRectNull;
    auto place = [&](CGRect box) {
        const CGRect text = vertical ? CGRectInset(box, 0, 1) : CGRectInset(box, 3, 0);
        if (!CGRectIsNull(lastLabel) && CGRectIntersectsRect(text, lastLabel)) return false;
        lastLabel = text;
        return true;
    };
    for (const BarScale::Tick &t : scale.ticks(length, labelPx)) {
        NSString *label = withMinus(t.label > 0 ? [NSString stringWithFormat:@"+%d", t.label]
                                                : [NSString stringWithFormat:@"%d", t.label]);
        if (vertical) {
            const CGFloat y = std::round(CGRectGetMaxY(area) - t.pos * length);
            const CGFloat tick = t.major ? 3.0 : 2.0;
            CGContextFillRect(ctx, CGRectMake(area.origin.x, y - 0.5, tick, 1.0));
            if (bothSides) CGContextFillRect(ctx, CGRectMake(CGRectGetMaxX(area) - tick, y - 0.5, tick, 1.0));
            if (t.major) {
                const CGFloat boxH = 12.0 * ts;
                CGRect box = CGRectMake(area.origin.x + (bothSides ? 3 : 4), y - boxH / 2, area.size.width - (bothSides ? 6 : 4), boxH);
                // Keep the end labels inside the scale.
                box.origin.y = std::max(area.origin.y - boxH / 2, std::min(CGRectGetMaxY(area) - boxH * 0.67, box.origin.y));
                if (place(box)) drawText(label, box, font, fg, bothSides ? Align::Centre : Align::Left);
            }
        } else {
            const CGFloat x = std::round(area.origin.x + t.pos * length);
            const CGFloat tick = t.major ? 3.0 : 2.0;
            CGContextFillRect(ctx, CGRectMake(x - 0.5, area.origin.y, 1.0, tick));
            if (bothSides) CGContextFillRect(ctx, CGRectMake(x - 0.5, CGRectGetMaxY(area) - tick, 1.0, tick));
            if (t.major) {
                CGRect box = CGRectMake(x - 14 * ts, area.origin.y, 28 * ts, area.size.height);
                box.origin.x = std::max(area.origin.x - 4, std::min(CGRectGetMaxX(area) - 24 * ts, box.origin.x));
                if (place(box)) drawText(label, box, font, fg);
            }
        }
    }
}

// The LUFS scale: ticks on the side facing the bars, the target in bold.
void drawLoudnessTicks(CGContextRef ctx, CGRect area, bool vertical, const LoudnessScale &scale,
                       const DisplaySettings &s) {
    const CGFloat ts = s.textScale;
    const Palette &p = s.palette;
    NSFont *font = systemFont(9.0 * ts, NSFontWeightRegular);
    NSFont *bold = systemFont(9.0 * ts, NSFontWeightBold);
    const double length = vertical ? area.size.height : area.size.width;
    const double labelPx = (vertical ? 12.0 : 26.0) * ts;
    for (const LoudnessScale::Tick &t : scale.ticks(length, labelPx)) {
        NSString *label = std::fabs(t.lufs) < 0.05 ? @"0" : withMinus([NSString stringWithFormat:@"%g", t.lufs]);
        NSColor *fg = t.target ? color(p.text) : color(p.text, 0.6);
        CGContextSetFillColorWithColor(ctx, t.target ? cg(p.text) : cg(p.text, 0.3));
        if (vertical) {
            const CGFloat y = std::round(CGRectGetMaxY(area) - t.pos * length);
            CGContextFillRect(ctx, CGRectMake(area.origin.x, y - 0.5, 3.0, 1.0));
            const CGFloat boxH = 12.0 * ts;
            CGRect box = CGRectMake(area.origin.x + 4, y - boxH / 2, area.size.width - 4, boxH);
            box.origin.y = std::max(area.origin.y - boxH / 2, std::min(CGRectGetMaxY(area) - boxH * 0.67, box.origin.y));
            drawText(label, box, t.target ? bold : font, fg, Align::Left);
        } else {
            const CGFloat x = std::round(area.origin.x + t.pos * length);
            CGContextFillRect(ctx, CGRectMake(x - 0.5, area.origin.y, 1.0, 3.0));
            CGRect box = CGRectMake(x - 14 * ts, area.origin.y + 2, 28 * ts, area.size.height - 2);
            box.origin.x = std::max(area.origin.x - 4, std::min(CGRectGetMaxX(area) - 24 * ts, box.origin.x));
            drawText(label, box, t.target ? bold : font, fg);
        }
    }
}

#pragma mark - Figures

// Correlation (-1..+1) or balance (L..R) row: name, bar from the centre,
// value.
void drawStereoRow(CGContextRef ctx, CGRect row, double value, bool silent, bool balance, const DisplaySettings &s) {
    const Palette &p = s.palette;
    const CGFloat t = s.textScale;
    NSColor *dim = color(p.text, 0.6);
    const CGFloat nameW = 34.0 * t, valueW = 42.0 * t;
    drawIfFits([[NSAttributedString alloc] initWithString:balance ? @"BAL" : @"CORR" attributes:labelAttrs(t, dim)],
               CGRectMake(row.origin.x, row.origin.y, nameW, row.size.height), Align::Left);
    CGFloat x0 = row.origin.x + nameW, x1 = CGRectGetMaxX(row) - valueW - 6.0;
    // End marks where the row is long enough.
    if (x1 - x0 > 150.0 * t) {
        const CGFloat endW = 16.0 * t;
        NSFont *font = systemFont(9.0 * t, NSFontWeightRegular);
        drawText(balance ? @"L" : withMinus(@"-1"), CGRectMake(x0, row.origin.y, endW, row.size.height), font, dim, Align::Left);
        drawText(balance ? @"R" : @"+1", CGRectMake(x1 - endW, row.origin.y, endW, row.size.height), font, dim, Align::Right);
        x0 += endW + 4.0;
        x1 -= endW + 4.0;
    }

    uint32_t c = p.safe;
    double v = 0.0;
    if (!silent) {
        if (balance) {
            v = std::max(-1.0, std::min(1.0, value / 12.0));   // full deflection at 12 dB
            c = std::fabs(value) > 3.0 ? p.warn : p.safe;
        } else {
            v = std::max(-1.0, std::min(1.0, value));
            // Colour by the number shown, so "0.00" is never red.
            const double shown = std::round(value * 100.0) / 100.0;
            c = shown < 0 ? p.over : (shown < 0.2 ? p.warn : p.safe);
        }
    }
    const CGFloat barH = 6.0;
    const CGRect track = CGRectMake(x0, std::round(CGRectGetMidY(row) - barH / 2.0), std::max(0.0, x1 - x0), barH);
    fillRounded(ctx, track, 3.0, cg(p.text, p.dark ? 0.07 : 0.10));
    const CGFloat mid = std::round(CGRectGetMidX(track));
    if (!silent) {
        const CGFloat x = mid + v * track.size.width / 2.0;
        fillRounded(ctx, CGRectMake(std::min(mid, x), track.origin.y, std::max(2.0, std::fabs(x - mid)), barH), 3.0, cg(c));
    }
    CGContextSetFillColorWithColor(ctx, cg(p.text, 0.35));
    CGContextFillRect(ctx, CGRectMake(mid - 0.5, track.origin.y - 3, 1, barH + 6));

    NSString *text;
    if (silent) {
        text = @"–";
    } else if (balance) {
        text = std::fabs(value) < 0.05 ? @"0.0" : [NSString stringWithFormat:@"%.1f %@", std::fabs(value), value < 0 ? @"L" : @"R"];
    } else {
        text = std::fabs(value) < 0.005 ? @"0.00" : withMinus([NSString stringWithFormat:value > 0 ? @"+%.2f" : @"%.2f", value]);
    }
    drawText(text, CGRectMake(CGRectGetMaxX(row) - valueW, row.origin.y, valueW, row.size.height),
             systemFont(12.0 * t, NSFontWeightSemibold), balance || silent ? color(p.text, 0.95) : color(c), Align::Right);
}

// Compact figures: one name, number and unit in a row.
void drawStatCell(CGRect cell, NSString *label, NSString *value, NSString *unit, NSColor *valueColor,
                  const DisplaySettings &s) {
    const CGFloat t = s.textScale;
    NSFont *labelFont = [NSFont systemFontOfSize:8.5 * t weight:NSFontWeightSemibold];
    NSFont *valueFont = systemFont(11.0 * t, NSFontWeightSemibold);
    NSFont *unitFont = [NSFont systemFontOfSize:8.0 * t];
    const CGFloat labelW = 24.0 * t, unitW = 30.0 * t;
    drawText(label, CGRectMake(cell.origin.x, cell.origin.y, labelW, cell.size.height), labelFont,
             color(s.palette.text, 0.6), Align::Left);
    drawText(value, CGRectMake(cell.origin.x + labelW, cell.origin.y, cell.size.width - labelW - unitW, cell.size.height),
             valueFont, valueColor, Align::Right);
    drawText(unit, CGRectMake(CGRectGetMaxX(cell) - unitW + 3, cell.origin.y, unitW - 3, cell.size.height), unitFont,
             color(s.palette.text, 0.6), Align::Left);
}

// Large figures: a name above a number with its unit.
void drawFigure(CGRect cell, NSString *name, NSString *value, NSString *unit, NSColor *valueColor, CGFloat valueSize,
                const DisplaySettings &s) {
    const CGFloat t = s.textScale;
    NSColor *dim = color(s.palette.text, 0.6);
    const CGFloat nameH = 12.0 * t;
    drawIfFits([[NSAttributedString alloc] initWithString:name attributes:labelAttrs(t, dim)],
               CGRectMake(cell.origin.x, cell.origin.y, cell.size.width, nameH), Align::Left);
    NSFont *valueFont = systemFont(valueSize, NSFontWeightSemibold);
    NSFont *unitFont = [NSFont systemFontOfSize:std::max(9.0 * t, valueSize * 0.36)];
    NSMutableAttributedString *a = [[NSMutableAttributedString alloc]
        initWithString:value attributes:@{ NSFontAttributeName: valueFont, NSForegroundColorAttributeName: valueColor }];
    [a appendAttributedString:[[NSAttributedString alloc]
        initWithString:[@" " stringByAppendingString:unit]
            attributes:@{ NSFontAttributeName: unitFont, NSForegroundColorAttributeName: dim }]];
    const CGRect box = CGRectMake(cell.origin.x, cell.origin.y + nameH, cell.size.width, cell.size.height - nameH);
    if (!drawIfFits(a, box, Align::Left)) drawText(value, box, valueFont, valueColor, Align::Left);
}

// The reset button: a rounded square with a circular arrow.
void drawResetButton(CGContextRef ctx, CGRect r, const Palette &p) {
    CGPathRef path = CGPathCreateWithRoundedRect(CGRectInset(r, 0.5, 0.5), 5, 5, NULL);
    CGContextAddPath(ctx, path);
    CGContextSetFillColorWithColor(ctx, cg(p.text, p.dark ? 0.05 : 0.06));
    CGContextFillPath(ctx);
    CGContextAddPath(ctx, path);
    CGContextSetStrokeColorWithColor(ctx, cg(p.text, 0.14));
    CGContextSetLineWidth(ctx, 1.0);
    CGContextStrokePath(ctx);
    CGPathRelease(path);

    const CGFloat cx = CGRectGetMidX(r), cy = CGRectGetMidY(r), rad = r.size.width * 0.24;
    CGContextSetStrokeColorWithColor(ctx, cg(p.text, 0.75));
    CGContextSetLineWidth(ctx, 1.5);
    CGContextSetLineCap(ctx, kCGLineCapRound);
    CGContextSetLineJoin(ctx, kCGLineJoinRound);
    // Arc from the top-left round to the left (flipped context: y grows down).
    const CGFloat a0 = -kPi * 0.75, a1 = kPi * 0.95;
    CGContextAddArc(ctx, cx, cy, rad, a0, a1, 0);
    CGContextStrokePath(ctx);
    // Arrow head at the start of the arc, pointing back along it.
    const CGPoint tip = CGPointMake(cx + rad * std::cos(a0), cy + rad * std::sin(a0));
    const CGFloat h = rad * 0.7;
    CGContextMoveToPoint(ctx, tip.x - h, tip.y);
    CGContextAddLineToPoint(ctx, tip.x, tip.y);
    CGContextAddLineToPoint(ctx, tip.x, tip.y - h);
    CGContextStrokePath(ctx);
}

NSString *formatElapsed(double seconds) {
    const long s = std::max(0L, (long)seconds);
    if (s >= 3600) return [NSString stringWithFormat:@"%ld:%02ld:%02ld", s / 3600, (s / 60) % 60, s % 60];
    return [NSString stringWithFormat:@"%02ld:%02ld", s / 60, s % 60];
}

} // namespace

#pragma mark - Entry points

void MeterRenderer::draw(CGContextRef ctx, CGRect bounds, const DisplaySettings &s, const Snapshot &snap,
                         Pass pass) {
    _bounds = bounds;
    _analog = s.style == MeterStyle::Analog;
    if (pass == Pass::Overlay && !_analog) return;  // the bars have nothing above them
    if ((pass == Pass::All || pass == Pass::Static) && (s.palette.background >> 24) != 0) {
        CGContextSetFillColorWithColor(ctx, cg(s.palette.background));
        CGContextFillRect(ctx, bounds);
    }
    if (_analog) drawAnalog(ctx, bounds, s, snap, pass);
    else drawDigital(ctx, bounds, s, snap, pass);
}

HitArea MeterRenderer::hitTest(CGPoint p) const {
    if (_analog) return CGRectContainsPoint(_bounds, p) ? HitArea::Peaks : HitArea::None;
    auto in = [&](const meter_layout::Rect &r) { return !r.empty() && CGRectContainsPoint(CGRectInset(toCG(r), -3, -3), p); };
    if (in(_layout.reset)) return HitArea::Reset;
    if (in(_layout.clip[0]) || in(_layout.clip[1])) return HitArea::Peaks;
    if (in(_layout.stats) || in(_layout.bar[BarM]) || in(_layout.bar[BarS]) ||
        in(_layout.readout[BarM]) || in(_layout.readout[BarS])) return HitArea::Loudness;
    if (in(_layout.bar[BarL]) || in(_layout.bar[BarR]) || in(_layout.readout[BarL]) ||
        in(_layout.readout[BarR]) || in(_layout.scale)) return HitArea::Peaks;
    return HitArea::None;
}

#pragma mark - Digital

void MeterRenderer::drawDigital(CGContextRef ctx, CGRect bounds, const DisplaySettings &s, const Snapshot &snap,
                                Pass pass) {
    const bool drawStatic = pass == Pass::All || pass == Pass::Static;
    const bool drawLive = pass == Pass::All || pass == Pass::Live;
    const Palette &p = s.palette;
    Input in;
    in.width = bounds.size.width;
    in.height = bounds.size.height;
    in.orientation = s.orientation;
    in.readouts = s.showReadouts;
    in.loudness = s.showLoudness;
    in.correlation = s.showCorrelation;
    in.balance = s.showBalance;
    in.text = s.textScale;
    _layout = layout(in);
    const Result &L = _layout;
    const bool vertical = L.vertical;
    const CGFloat t = s.textScale;

    CGContextSaveGState(ctx);
    CGContextTranslateCTM(ctx, bounds.origin.x, bounds.origin.y);

    // dBFS shows overs up to +3; K-system scales already run above their reference.
    const bool dbfs = s.scale == ScaleType::Dbfs;
    const BarScale levelScale(s.floorDb, s.spacing, s.kReference(), dbfs ? 3.0 : 0.0);
    const LoudnessScale loudScale(s.loudnessTarget);
    const double headroom = dbfs ? levelScale.position(0.0) : 2.0;
    Zones levelZones { levelScale.position(s.warnStart()), levelScale.position(s.overStart()), p.safe, p.warn, p.over };
    // Loudness bars: their own colour up to the target, warning colour above.
    const double targetPos = loudScale.position(s.loudnessTarget);
    Zones loudZones { targetPos, 2.0, p.loudness, p.warn, p.over };

    // Level bars: thick RMS, thin peak behind it, white hold marker.
    for (int c = 0; c < 2 && drawLive; ++c) {
        if (L.bar[c].empty()) continue;
        const ChannelReading &r = snap.ch[c];
        BarPositions v { 0.0, 0.0, levelScale.position(r.holdDb), headroom };
        switch (s.barMode) {
            case BarMode::Peak: v.solid = levelScale.position(r.peakDb); break;
            case BarMode::Rms:  v.solid = levelScale.position(r.rmsDb); v.hold = 0.0; break;
            default:            v.solid = levelScale.position(r.rmsDb); v.light = levelScale.position(r.peakDb); break;
        }
        drawBar(ctx, toCG(L.bar[c]), vertical, v, levelZones, s);
    }
    // Loudness bars with the target line.
    for (int i = BarM; i <= BarS && drawLive; ++i) {
        if (L.bar[i].empty()) continue;
        const double lufs = i == BarM ? snap.momentary : snap.shortTerm;
        const BarPositions v { std::isfinite(lufs) ? loudScale.position(lufs) : 0.0, 0.0, 0.0, 2.0 };
        drawBar(ctx, toCG(L.bar[i]), vertical, v, loudZones, s);
        drawMarker(ctx, toCG(L.bar[i]), vertical, targetPos, 1.0, cg(p.text, 0.7));
    }

    if (drawStatic) {
        if (!L.scale.empty()) drawScaleTicks(ctx, toCG(L.scale), vertical, levelScale, s, true);
        if (!L.loudnessScale.empty()) drawLoudnessTicks(ctx, toCG(L.loudnessScale), vertical, loudScale, s);
        if (!L.divider.empty()) {
            CGContextSetFillColorWithColor(ctx, cg(p.text, p.dark ? 0.10 : 0.14));
            CGContextFillRect(ctx, toCG(L.divider));
        }

        // Group headers
        NSString *unit = dbfs ? @"dBFS" : [NSString stringWithFormat:@"K−%d", (int)-s.kReference()];
        NSString *target = withMinus([NSString stringWithFormat:@" — target %d LUFS", (int)s.loudnessTarget]);
        const Align headerAlign = vertical ? Align::Centre : Align::Left;
        if (!L.header[0].empty()) {
            drawHeader(toCG(L.header[0]), headerAlign, s,
                       { { [@"PEAK · " stringByAppendingString:unit], nil }, { @"PEAK", nil } });
        }
        if (!L.header[1].empty()) {
            if (vertical) {
                drawHeader(toCG(L.header[1]), headerAlign, s, { { @"LOUDNESS · LUFS", nil }, { @"LOUDNESS", nil }, { @"LUFS", nil } });
            } else {
                drawHeader(toCG(L.header[1]), headerAlign, s,
                           { { @"LOUDNESS · LUFS", target }, { @"LOUDNESS · LUFS", nil }, { @"LOUDNESS", nil } });
            }
        }
        if (!L.columnHeader[0].empty()) drawHeader(toCG(L.columnHeader[0]), Align::Right, s, { { @"HOLD", nil } });
        if (!L.columnHeader[1].empty()) drawHeader(toCG(L.columnHeader[1]), Align::Right, s, { { @"NOW", nil } });

        // Row and column names
        NSColor *labelColor = color(p.text, 0.78);
        static NSString *const kNames[BarCount] = { @"L", @"R", @"MOM", @"ST" };
        for (int i = 0; i < BarCount; ++i) {
            if (L.label[i].empty() || L.bar[i].empty()) continue;
            // Names shrink with a short row, and give up below legible.
            const CGFloat size = std::min(11.0 * t, L.label[i].h * 0.85);
            if (size < 6.5) continue;
            drawText(kNames[i], toCG(L.label[i]), [NSFont systemFontOfSize:size weight:NSFontWeightSemibold], labelColor,
                     vertical ? Align::Centre : Align::Left);
        }
        NSFont *unitFont = [NSFont systemFontOfSize:9 * t];
        if (!L.scaleUnit[0].empty()) {
            drawText(dbfs ? @"dB" : [NSString stringWithFormat:@"K−%d", (int)-s.kReference()], toCG(L.scaleUnit[0]),
                     unitFont, color(p.text, 0.6));
        }
        if (!L.scaleUnit[1].empty()) drawText(@"LUFS", toCG(L.scaleUnit[1]), unitFont, color(p.text, 0.6));
    }
    if (!drawLive) {
        CGContextRestoreGState(ctx);
        return;
    }

    // Clip pips: latched until clicked.
    for (int c = 0; c < 2; ++c) {
        if (L.clip[c].empty() || L.bar[c].empty()) continue;
        fillRounded(ctx, toCG(L.clip[c]), 2.0, snap.ch[c].clip ? cg(p.over) : cg(p.text, p.dark ? 0.10 : 0.14));
    }

    // Readouts: the held peak for L / R (as the white marker shows), the
    // current loudness for MOM / ST.
    NSFont *readoutFont = systemFont(13 * t, NSFontWeightSemibold);
    for (int i = 0; i < BarCount; ++i) {
        if (L.readout[i].empty() || L.bar[i].empty()) continue;
        const CGRect box = toCG(L.readout[i]);
        const Align align = vertical ? Align::Centre : Align::Right;
        if (i <= BarR) {
            const ChannelReading &r = snap.ch[i];
            const double shown = s.barMode == BarMode::Rms ? r.rmsDb : r.holdDb;
            drawText(formatSigned(shown, s.floorDb - 0.05), box, readoutFont,
                     shown > 0.0 ? color(p.over) : color(p.text, 0.95), align);
        } else {
            const double v = i == BarM ? snap.momentary : snap.shortTerm;
            const bool above = std::isfinite(v) && v > s.loudnessTarget;
            drawText(formatLufs(v), box, readoutFont, above ? color(p.warn) : color(p.text, 0.95), align);
        }
    }

    // Figures
    NSColor *fg = color(p.text, 0.95);
    const double plr = std::isfinite(snap.integrated) && snap.truePeakMaxDb > -99 ?
                       snap.truePeakMaxDb - snap.integrated : NAN;
    NSString *tpUnit = s.truePeak ? @"dBTP" : @"dBFS";
    NSColor *tpColor = snap.truePeakMaxDb > 0.0 ? color(p.over) : fg;
    NSString *lra = std::isfinite(snap.integrated) ? [NSString stringWithFormat:@"%.1f", snap.range] : @"–";
    NSString *plrText = std::isfinite(plr) ? [NSString stringWithFormat:@"%.1f", plr] : @"–";
    if (L.figures == Figures::Full) {
        drawFigure(toCG(L.integrated), @"INTEGRATED", formatLufs(snap.integrated), @"LUFS", fg,
                   std::floor((L.integrated.h - 12.0 * t) * 0.8), s);
        const CGFloat gridSize = std::floor(15.0 * t);
        drawFigure(toCG(L.grid[0]), @"LRA", lra, @"LU", fg, gridSize, s);
        drawFigure(toCG(L.grid[1]), s.truePeak ? @"TP MAX" : @"PK MAX", formatSigned(snap.truePeakMaxDb), tpUnit,
                   tpColor, gridSize, s);
        drawFigure(toCG(L.grid[2]), @"PLR", plrText, @"LU", fg, gridSize, s);
        if (s.showElapsed && !L.elapsed.empty()) {
            drawText(formatElapsed(snap.measuredSeconds), toCG(L.elapsed), systemFont(12 * t, NSFontWeightRegular),
                     color(p.text, 0.78), Align::Right);
        }
        if (!L.reset.empty()) drawResetButton(ctx, toCG(L.reset), p);
    } else if (L.figures == Figures::Compact) {
        const CGRect st = toCG(L.stats);
        const CGFloat rowH = L.m.statsRow;
        NSString *tpLabel = s.truePeak ? @"TP" : @"PK";
        if (L.statsTwoColumns) {
            const CGFloat colW = std::floor((st.size.width - 8.0) / 2.0);
            const CGRect c00 = CGRectMake(st.origin.x, st.origin.y, colW, rowH);
            const CGRect c01 = CGRectMake(st.origin.x + colW + 8.0, st.origin.y, colW, rowH);
            drawStatCell(c00, @"I", formatLufs(snap.integrated), @"LUFS", fg, s);
            drawStatCell(c01, @"LRA", lra, @"LU", fg, s);
            drawStatCell(CGRectOffset(c00, 0, rowH + 1), tpLabel, formatSigned(snap.truePeakMaxDb), tpUnit, tpColor, s);
            drawStatCell(CGRectOffset(c01, 0, rowH + 1), @"PLR", plrText, @"LU", fg, s);
        } else {
            drawStatCell(CGRectMake(st.origin.x, st.origin.y, st.size.width, rowH), @"I", formatLufs(snap.integrated),
                         @"LUFS", fg, s);
            drawStatCell(CGRectMake(st.origin.x, st.origin.y + rowH + 1, st.size.width, rowH), tpLabel,
                         formatSigned(snap.truePeakMaxDb), tpUnit, tpColor, s);
        }
    }

    // Stereo
    if (!L.correlation.empty()) {
        drawStereoRow(ctx, toCG(L.correlation), snap.correlation, snap.stereoSilent && snap.channels != 1, false, s);
    }
    if (!L.balance.empty()) {
        drawStereoRow(ctx, toCG(L.balance), snap.balanceDb, snap.stereoSilent, true, s);
    }

    CGContextRestoreGState(ctx);
}

#pragma mark - Analog

namespace {

struct FaceColors {
    uint32_t faceCentre, faceEdge;   // backlight gradient
    uint32_t ink;                    // scale, numbers
    uint32_t red;                    // +0..+3 zone
    uint32_t needle[2];              // per channel (second used on a shared face)
    uint32_t bezel;
    uint32_t pivot;
    CGFloat glass;                   // glare strength
};

FaceColors faceColors(const DisplaySettings &s) {
    const Palette &p = s.palette;
    switch (s.face) {
        case FaceStyle::Dark:
            return { 0xFF26282B, 0xFF121315, 0xFFE8E4DA, 0xFFFF5A3C, { 0xFFFFB347, 0xFF7FC8FF },
                     0xFF050505, 0xFF3A3C40, 0.07 };
        case FaceStyle::Theme: {
            // Face slightly off the panel background so it reads as a meter.
            const uint32_t bg = p.background | 0xFF000000u;
            auto mix = [](uint32_t a, uint32_t b, double t) {
                auto ch = [&](int sh) {
                    return (uint32_t)std::lround(((a >> sh) & 0xFF) * (1 - t) + ((b >> sh) & 0xFF) * t) << sh;
                };
                return 0xFF000000u | ch(16) | ch(8) | ch(0);
            };
            const uint32_t centre = mix(bg, p.text, p.dark ? 0.10 : 0.04);
            return { centre, bg, p.text, p.over, { p.safe, p.loudness },
                     mix(bg, 0xFF000000u, 0.5), mix(bg, p.text, 0.25), p.dark ? 0.05 : 0.10 };
        }
        case FaceStyle::Vintage:
        default:
            return { 0xFFFFF3CF, 0xFFE2C27A, 0xFF231F1A, 0xFFC4291C, { 0xFF161412, 0xFFB3241A },
                     0xFF1C1A17, 0xFF2A2724, 0.16 };
    }
}

CGPoint polar(CGPoint pivot, double radius, double degrees) {
    const double a = degrees * kPi / 180.0;
    // Angle from vertical, y grows downward.
    return CGPointMake(pivot.x + radius * std::sin(a), pivot.y - radius * std::cos(a));
}

void strokeArc(CGContextRef ctx, CGPoint pivot, double radius, double fromDeg, double toDeg, CGFloat width, CGColorRef c) {
    // CG angles: from +x axis, counter-clockwise in a y-up space; our CTM is
    // flipped, so build the arc from sampled points instead.
    const int steps = std::max(8, (int)std::fabs(toDeg - fromDeg));
    CGContextBeginPath(ctx);
    for (int i = 0; i <= steps; ++i) {
        const CGPoint pt = polar(pivot, radius, fromDeg + (toDeg - fromDeg) * i / steps);
        if (i == 0) CGContextMoveToPoint(ctx, pt.x, pt.y);
        else CGContextAddLineToPoint(ctx, pt.x, pt.y);
    }
    CGContextSetStrokeColorWithColor(ctx, c);
    CGContextSetLineWidth(ctx, width);
    CGContextStrokePath(ctx);
}

// Where everything on one face goes. All three passes work from the same
// numbers, so the layers they draw line up exactly.
struct FaceGeometry {
    bool tooSmall = true;          // nothing is drawn in such a cell
    CGRect face, inner;            // bezel outline, window inside it
    CGFloat corner, H, Wd, line;
    double R, half, zeroDeg;       // scale radius, half sweep, 0 VU angle
    CGPoint pivot;
    CGPoint ledCentre;
    CGFloat ledR;
};

FaceGeometry faceGeometry(CGRect cell) {
    FaceGeometry g;
    // A classic face is about 1.55 : 1.
    const CGFloat aspect = 1.55;
    CGFloat w = cell.size.width, h = w / aspect;
    if (h > cell.size.height) { h = cell.size.height; w = h * aspect; }
    if (w < 40 || h < 26) return g;
    g.tooSmall = false;
    g.face = CGRectMake(std::round(CGRectGetMidX(cell) - w / 2), std::round(CGRectGetMidY(cell) - h / 2),
                        std::round(w), std::round(h));
    g.corner = std::max(3.0, w * 0.035);
    const CGFloat bezelW = std::max(1.5, w * 0.012);
    g.inner = CGRectInset(g.face, bezelW, bezelW);
    g.H = g.inner.size.height;
    g.Wd = g.inner.size.width;
    // Radius chosen so the outer numbers at both ends stay on the face.
    g.R = std::min(0.80 * g.H, 0.52 * g.Wd);
    g.pivot = CGPointMake(CGRectGetMidX(g.inner), g.inner.origin.y + 0.30 * g.H + g.R);
    g.half = vu_face::kSweepDegrees / 2.0;
    g.zeroDeg = vu_face::angle(0.0);
    g.line = std::max(1.0, g.H * 0.008);
    g.ledR = std::max(2.5, g.H * 0.035);
    g.ledCentre = CGPointMake(CGRectGetMaxX(g.inner) - g.Wd * 0.08, g.inner.origin.y + g.H * 0.13);
    return g;
}

// Clip to the window inside the bezel (caller saves and restores the state).
void clipToWindow(CGContextRef ctx, const FaceGeometry &g) {
    CGPathRef innerPath = CGPathCreateWithRoundedRect(g.inner, g.corner * 0.8, g.corner * 0.8, NULL);
    CGContextAddPath(ctx, innerPath);
    CGContextClip(ctx);
    CGPathRelease(innerPath);
}

// Everything under the needles that only changes with the settings or the
// size: bezel, backlight, scales, legend and captions.
void drawFaceStatic(CGContextRef ctx, const FaceGeometry &g, const FaceColors &fc, const DisplaySettings &s,
                    const int *channels, int needleCount, NSString *caption) {
    const CGRect inner = g.inner;
    const CGFloat H = g.H, Wd = g.Wd, line = g.line;
    const double R = g.R, half = g.half, zeroDeg = g.zeroDeg;
    const CGPoint pivot = g.pivot;

    CGContextSaveGState(ctx);

    // Bezel and face
    CGPathRef outer = CGPathCreateWithRoundedRect(g.face, g.corner, g.corner, NULL);
    CGContextAddPath(ctx, outer);
    CGContextSetFillColorWithColor(ctx, cg(fc.bezel));
    CGContextFillPath(ctx);
    CGPathRelease(outer);
    clipToWindow(ctx, g);

    // Backlight: brightest low in the middle, falling off to the edges.
    {
        CGColorSpaceRef space = kathos::ui::createThemeColorSpace();
        CGColorRef stops[2] = { cg(fc.faceCentre), cg(fc.faceEdge) };
        CFArrayRef arr = CFArrayCreate(NULL, (const void **)stops, 2, &kCFTypeArrayCallBacks);
        const CGFloat locs[2] = { 0.0, 1.0 };
        CGGradientRef grad = CGGradientCreateWithColors(space, arr, locs);
        const CGPoint c = CGPointMake(CGRectGetMidX(inner), inner.origin.y + inner.size.height * 0.78);
        CGContextDrawRadialGradient(ctx, grad, c, 0, c, inner.size.width * 0.72, kCGGradientDrawsAfterEndLocation);
        CGGradientRelease(grad);
        CFRelease(arr);
        CGColorSpaceRelease(space);
    }

    // Scale arc, red zone above 0 VU
    strokeArc(ctx, pivot, R, -half, zeroDeg, line, cg(fc.ink));
    strokeArc(ctx, pivot, R + H * 0.022, zeroDeg, half, H * 0.04, cg(fc.red));
    strokeArc(ctx, pivot, R, zeroDeg, half, line, cg(fc.red));

    // Tick marks and numbers
    NSFont *numFont = [NSFont systemFontOfSize:std::max(7.0, H * 0.085) weight:NSFontWeightMedium];
    CGContextSetLineCap(ctx, kCGLineCapButt);
    for (double vu : vu_face::majorMarks()) {
        const double deg = vu_face::angle(vu);
        const uint32_t ink = vu > 0 ? fc.red : fc.ink;
        CGContextSetStrokeColorWithColor(ctx, cg(ink));
        CGContextSetLineWidth(ctx, line * 1.4);
        const CGPoint a = polar(pivot, R, deg), b = polar(pivot, R + H * 0.075, deg);
        CGContextMoveToPoint(ctx, a.x, a.y);
        CGContextAddLineToPoint(ctx, b.x, b.y);
        CGContextStrokePath(ctx);
        const CGPoint t = polar(pivot, R + H * 0.15, deg);
        NSString *label = [NSString stringWithFormat:@"%d", (int)std::fabs(vu)];
        drawText(label, CGRectMake(t.x - H * 0.12, t.y - H * 0.06, H * 0.24, H * 0.12), numFont, color(ink));
    }
    for (double vu : vu_face::minorMarks()) {
        const double deg = vu_face::angle(vu);
        CGContextSetStrokeColorWithColor(ctx, cg(vu > 0 ? fc.red : fc.ink));
        CGContextSetLineWidth(ctx, line);
        const CGPoint a = polar(pivot, R, deg), b = polar(pivot, R + H * 0.045, deg);
        CGContextMoveToPoint(ctx, a.x, a.y);
        CGContextAddLineToPoint(ctx, b.x, b.y);
        CGContextStrokePath(ctx);
    }
    // Signs just inside the ends of the scale
    NSFont *signFont = [NSFont systemFontOfSize:std::max(7.0, H * 0.09) weight:NSFontWeightMedium];
    {
        const CGPoint l = polar(pivot, R - H * 0.14, -half + 3.0);
        const CGPoint r = polar(pivot, R - H * 0.12, half - 3.0);
        drawText(@"−", CGRectMake(l.x - H * 0.08, l.y - H * 0.07, H * 0.16, H * 0.14), signFont, color(fc.ink));
        drawText(@"+", CGRectMake(r.x - H * 0.08, r.y - H * 0.07, H * 0.16, H * 0.14), signFont, color(fc.red));
    }

    // Percentage scale inside the arc (100% = 0 VU)
    NSFont *pctFont = [NSFont systemFontOfSize:std::max(6.0, H * 0.052)];
    NSColor *pctColor = color(fc.ink, 0.75);
    const double pctR = R - H * 0.03;
    strokeArc(ctx, pivot, pctR, vu_face::angle(-60.0), zeroDeg, line * 0.7, cg(fc.ink, 0.6));
    for (int pct = 0; pct <= 100; pct += 20) {
        const double deg = -half + vu_face::percentFraction(pct) * vu_face::kSweepDegrees;
        CGContextSetStrokeColorWithColor(ctx, cg(fc.ink, 0.75));
        CGContextSetLineWidth(ctx, line * 0.8);
        const CGPoint a = polar(pivot, pctR, deg), b = polar(pivot, pctR - H * 0.035, deg);
        CGContextMoveToPoint(ctx, a.x, a.y);
        CGContextAddLineToPoint(ctx, b.x, b.y);
        CGContextStrokePath(ctx);
        if (pct > 0) {
            const CGPoint t = polar(pivot, pctR - H * 0.085, deg);
            drawText([NSString stringWithFormat:@"%d", pct], CGRectMake(t.x - H * 0.09, t.y - H * 0.04, H * 0.18, H * 0.08),
                     pctFont, pctColor);
        }
    }

    // Legend
    NSString *legend = s.needle == NeedleBallistics::VU ? @"VU" : @"PPM";
    NSFont *legendFont = [NSFont systemFontOfSize:std::max(9.0, H * 0.17) weight:NSFontWeightRegular];
    drawText(legend, CGRectMake(inner.origin.x, inner.origin.y + H * 0.56, Wd, H * 0.2), legendFont, color(fc.ink, 0.9));
    if (caption.length) {
        // On a shared face each channel letter takes its needle's colour.
        NSFont *capFont = [NSFont systemFontOfSize:std::max(7.0, H * 0.075) weight:NSFontWeightSemibold];
        const CGRect capBox = CGRectMake(inner.origin.x + Wd * 0.05, inner.origin.y + H * 0.80, Wd * 0.25, H * 0.12);
        if (needleCount > 1) {
            NSMutableAttributedString *text = [[NSMutableAttributedString alloc] init];
            static NSString *const kLetters[2] = { @"L", @"R" };
            for (int i = 0; i < needleCount; ++i) {
                [text appendAttributedString:[[NSAttributedString alloc]
                    initWithString:[NSString stringWithFormat:@"%@%@", i ? @"  " : @"", kLetters[channels[i]]]
                        attributes:@{ NSFontAttributeName: capFont, NSForegroundColorAttributeName: color(fc.needle[i]) }]];
            }
            const NSSize sz = text.size;
            [text drawAtPoint:NSMakePoint(capBox.origin.x, capBox.origin.y + (capBox.size.height - sz.height) / 2)];
        } else {
            drawText(caption, capBox, capFont, color(fc.ink, 0.7), Align::Left);
        }
    }
    NSString *refText = [NSString stringWithFormat:@"0 = %.0f dBFS", s.referenceDbfs];
    NSFont *refFont = [NSFont systemFontOfSize:std::max(6.0, H * 0.05)];
    drawText(refText, CGRectMake(inner.origin.x + Wd * 0.62, inner.origin.y + H * 0.82, Wd * 0.34, H * 0.1),
             refFont, color(fc.ink, 0.55), Align::Right);

    CGContextRestoreGState(ctx);
}

// What moves: the peak LED and the needles. The LED is drawn whole here,
// label included: a lit dot's glow over a static label would cover it, and a
// lit dot over an unlit one would leave a dark fringe.
void drawFaceLive(CGContextRef ctx, const FaceGeometry &g, const FaceColors &fc, const DisplaySettings &s,
                  const Snapshot &snap, const int *channels, int needleCount) {
    const CGFloat H = g.H;
    CGContextSaveGState(ctx);
    clipToWindow(ctx, g);

    // Peak LED (any of this face's channels over the threshold)
    if (s.peakLed) {
        bool lit = false;
        for (int i = 0; i < needleCount; ++i) lit = lit || snap.ch[channels[i]].peakDb > s.peakLedDbfs;
        const CGFloat r = g.ledR;
        const CGPoint c = g.ledCentre;
        if (lit) {
            CGContextSaveGState(ctx);
            CGContextSetShadowWithColor(ctx, CGSizeZero, r * 3.0, cg(0xFFFF3B20));
            fillRounded(ctx, CGRectMake(c.x - r, c.y - r, 2 * r, 2 * r), r, cg(0xFFFF4A2E));
            CGContextRestoreGState(ctx);
        } else {
            fillRounded(ctx, CGRectMake(c.x - r, c.y - r, 2 * r, 2 * r), r, cg(0xFF5A1C14));
        }
        NSFont *ledFont = [NSFont systemFontOfSize:std::max(5.0, H * 0.042) weight:NSFontWeightSemibold];
        drawText(@"PEAK", CGRectMake(c.x - H * 0.1, c.y + r + 1, H * 0.2, H * 0.06), ledFont, color(fc.ink, 0.6));
    }

    // Needles, drawn last needle first so channel 0 sits on top
    const CGFloat needleW = std::max(1.0, H * 0.011);
    for (int i = needleCount - 1; i >= 0; --i) {
        const double deg = vu_face::angle(snap.ch[channels[i]].needleDb);
        const CGPoint tip = polar(g.pivot, g.R + H * 0.10, deg);
        const CGPoint base = polar(g.pivot, g.R * 0.32, deg);
        CGContextSaveGState(ctx);
        CGContextSetShadowWithColor(ctx, CGSizeMake(H * 0.012, H * 0.018), H * 0.012, cg(0xFF000000, 0.35));
        CGContextSetStrokeColorWithColor(ctx, cg(fc.needle[needleCount > 1 ? i : 0]));
        CGContextSetLineWidth(ctx, needleW);
        CGContextSetLineCap(ctx, kCGLineCapRound);
        CGContextMoveToPoint(ctx, base.x, base.y);
        CGContextAddLineToPoint(ctx, tip.x, tip.y);
        CGContextStrokePath(ctx);
        CGContextRestoreGState(ctx);
    }

    CGContextRestoreGState(ctx);
}

// What sits over the needles: pivot housing, glass glare, window shadow.
void drawFaceOverlay(CGContextRef ctx, const FaceGeometry &g, const FaceColors &fc) {
    const CGRect inner = g.inner;
    const CGFloat H = g.H, corner = g.corner;
    CGContextSaveGState(ctx);
    clipToWindow(ctx, g);

    // Pivot housing across the bottom edge
    {
        const CGFloat pr = H * 0.20;
        const CGPoint c = CGPointMake(CGRectGetMidX(inner), CGRectGetMaxY(inner) + pr * 0.35);
        CGContextSetFillColorWithColor(ctx, cg(fc.pivot));
        CGContextFillEllipseInRect(ctx, CGRectMake(c.x - pr * 1.25, c.y - pr, pr * 2.5, pr * 2));
    }

    // Glass glare over the upper half
    if (fc.glass > 0) {
        CGColorSpaceRef space = kathos::ui::createThemeColorSpace();
        CGColorRef stops[2] = { cg(0xFFFFFFFF, fc.glass), cg(0xFFFFFFFF, 0.0) };
        CFArrayRef arr = CFArrayCreate(NULL, (const void **)stops, 2, &kCFTypeArrayCallBacks);
        const CGFloat locs[2] = { 0.0, 1.0 };
        CGGradientRef grad = CGGradientCreateWithColors(space, arr, locs);
        CGContextDrawLinearGradient(ctx, grad, inner.origin, CGPointMake(inner.origin.x, inner.origin.y + H * 0.5), 0);
        CGGradientRelease(grad);
        CFRelease(arr);
        CGColorSpaceRelease(space);
    }

    CGContextRestoreGState(ctx);

    // Inner shadow along the top edge of the window
    CGContextSaveGState(ctx);
    clipToWindow(ctx, g);
    CGContextSetShadowWithColor(ctx, CGSizeMake(0, H * 0.02), H * 0.04, cg(0xFF000000, 0.45));
    CGContextSetStrokeColorWithColor(ctx, cg(0xFF000000));
    CGContextSetLineWidth(ctx, H * 0.04);
    CGPathRef ring = CGPathCreateWithRoundedRect(CGRectInset(inner, -H * 0.02, -H * 0.02), corner, corner, NULL);
    CGContextAddPath(ctx, ring);
    CGContextStrokePath(ctx);
    CGPathRelease(ring);
    CGContextRestoreGState(ctx);
}

void drawFace(CGContextRef ctx, CGRect cell, const DisplaySettings &s, const Snapshot &snap,
              const int *channels, int needleCount, NSString *caption, Pass pass) {
    const FaceGeometry g = faceGeometry(cell);
    if (g.tooSmall) return;
    const FaceColors fc = faceColors(s);
    if (pass == Pass::All || pass == Pass::Static) drawFaceStatic(ctx, g, fc, s, channels, needleCount, caption);
    if (pass == Pass::All || pass == Pass::Live) drawFaceLive(ctx, g, fc, s, snap, channels, needleCount);
    if (pass == Pass::All || pass == Pass::Overlay) drawFaceOverlay(ctx, g, fc);
}

} // namespace

void MeterRenderer::drawAnalog(CGContextRef ctx, CGRect bounds, const DisplaySettings &s, const Snapshot &snap,
                               Pass pass) {
    const CGRect area = CGRectInset(bounds, 4, 4);
    const bool mono = snap.channels == 1;
    NeedleLayout layout = s.needleLayout;
    if (mono) layout = NeedleLayout::Single;

    if (layout == NeedleLayout::Single) {
        static const int both[2] = { 0, 1 };
        static const int left[1] = { 0 };
        drawFace(ctx, area, s, snap, mono ? left : both, mono ? 1 : 2, mono ? @"MONO" : @"LR", pass);
        return;
    }
    // Two faces: side by side or stacked, whichever gives the bigger face.
    const CGFloat aspect = 1.55;
    auto faceArea = [&](CGFloat cw, CGFloat ch) {
        CGFloat w = cw, h = w / aspect;
        if (h > ch) { h = ch; w = h * aspect; }
        return w * h;
    };
    const CGFloat gap = 6.0;
    const bool sideBySide = faceArea((area.size.width - gap) / 2, area.size.height) >=
                            faceArea(area.size.width, (area.size.height - gap) / 2);
    CGRect a, b;
    if (sideBySide) {
        const CGFloat cw = (area.size.width - gap) / 2;
        a = CGRectMake(area.origin.x, area.origin.y, cw, area.size.height);
        b = CGRectMake(area.origin.x + cw + gap, area.origin.y, cw, area.size.height);
    } else {
        const CGFloat ch = (area.size.height - gap) / 2;
        a = CGRectMake(area.origin.x, area.origin.y, area.size.width, ch);
        b = CGRectMake(area.origin.x, area.origin.y + ch + gap, area.size.width, ch);
    }
    static const int l[1] = { 0 }, r[1] = { 1 };
    drawFace(ctx, a, s, snap, l, 1, @"L", pass);
    drawFace(ctx, b, s, snap, r, 1, @"R", pass);
}

} // namespace kathos::meter
