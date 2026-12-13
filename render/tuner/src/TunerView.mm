//
//  TunerView.mm
//  kathos-render
//

#import "kathos/render/TunerView.h"

#import "kathos/render/ThemeColor.h"

#include <kathos/pitch/Notes.h>

#include <algorithm>
#include <cmath>

namespace {

using namespace kathos::tuner;

constexpr double kPi = 3.14159265358979323846;
// Room above the arc for its labels.
constexpr CGFloat kArcLabelRoom = 22.0;
// The needle runs from this share of the radius out to the arc.
constexpr CGFloat kNeedleInner = 0.62;
// The arc runs from -50 cents at -kArcAngle to +50 at +kArcAngle (radians
// from straight up).
constexpr double kArcAngle = 50.0 * kPi / 180.0;
constexpr double kRange = 50.0;   // cents either side

// Below this height (history above or below) or width (history beside it)
// the combined view shows the needle alone.
constexpr CGFloat kMinCombinedHeight = 220.0;
constexpr CGFloat kMinCombinedWidth = 380.0;
// The needle's share of the combined view, stacked and side by side.
constexpr CGFloat kNeedleShareStacked = 0.56;
constexpr CGFloat kNeedleShareBeside = 0.46;
constexpr CGFloat kCombinedGap = 6.0;
// History-only view: the current note's strip along the top.
constexpr CGFloat kHeaderHeight = 30.0;
// History: room for the cents labels on the left, note labels on top.
constexpr CGFloat kHistoryLeft = 30.0;
constexpr CGFloat kHistoryTop = 16.0;
// A gap in the readings longer than this breaks the line.
constexpr double kMaxGapSeconds = 0.035;
// Notes shorter than this get no label in the history.
constexpr double kMinLabelledSeconds = 0.08;

NSColor *color(uint32_t argb, CGFloat alpha = 1.0) {
    NSColor *c = kathos::ui::colorFromARGB(argb);
    return alpha < 1.0 ? [c colorWithAlphaComponent:c.alphaComponent * alpha] : c;
}

NSFont *monoFont(CGFloat size, NSFontWeight weight = NSFontWeightRegular) {
    return [NSFont monospacedDigitSystemFontOfSize:size weight:weight];
}

enum class Align { Left, Centre, Right };

// Text in a box, vertically centred, shrunk to fit its width.
void drawText(NSString *text, CGRect box, NSFont *font, NSColor *fg, Align align = Align::Centre) {
    if (box.size.width <= 0 || text.length == 0) return;
    NSDictionary *attrs = @{NSFontAttributeName: font, NSForegroundColorAttributeName: fg};
    NSSize sz = [text sizeWithAttributes:attrs];
    if (sz.width > box.size.width && sz.width > 0) {
        const CGFloat size = std::max<CGFloat>(6.0, font.pointSize * box.size.width / sz.width);
        NSFont *smaller = [NSFont fontWithDescriptor:font.fontDescriptor size:size];
        attrs = @{NSFontAttributeName: smaller ? smaller : font, NSForegroundColorAttributeName: fg};
        sz = [text sizeWithAttributes:attrs];
    }
    CGFloat x = box.origin.x;
    if (align == Align::Centre) x += (box.size.width - sz.width) / 2.0;
    else if (align == Align::Right) x += box.size.width - sz.width;
    const CGFloat y = box.origin.y + (box.size.height - sz.height) / 2.0;
    [text drawAtPoint:NSMakePoint(x, y) withAttributes:attrs];
}

// "+3.2¢"; a minus sign rather than a hyphen.
NSString *centsText(double cents, bool decimals = true) {
    const double shown = decimals ? std::round(cents * 10.0) / 10.0 : std::round(cents);
    if (shown == 0.0) return decimals ? @"0.0¢" : @"0¢";
    NSString *number = [NSString stringWithFormat:decimals ? @"%.1f" : @"%.0f", std::fabs(shown)];
    return [NSString stringWithFormat:@"%@%@¢", shown > 0 ? @"+" : @"−", number];
}

NSString *hzText(double hz) {
    return hz >= 1000.0 ? [NSString stringWithFormat:@"%.1f Hz", hz] : [NSString stringWithFormat:@"%.2f Hz", hz];
}

// "C♯4" on one line, for small labels.
NSString *plainNoteName(int note, kathos::pitch::Accidentals accidentals) {
    const kathos::pitch::NoteName n = kathos::pitch::noteName(note, accidentals);
    NSString *accidental = n.accidental > 0 ? @"♯" : n.accidental < 0 ? @"♭" : @"";
    return [NSString stringWithFormat:@"%c%@%d", n.letter, accidental, n.octave];
}

// The note's letter large, the accidental raised and the octave lowered.
NSAttributedString *noteText(int note, kathos::pitch::Accidentals accidentals, CGFloat size, NSColor *fg) {
    const kathos::pitch::NoteName n = kathos::pitch::noteName(note, accidentals);
    NSFont *big = [NSFont systemFontOfSize:size weight:NSFontWeightSemibold];
    NSFont *small = [NSFont systemFontOfSize:size * 0.45 weight:NSFontWeightSemibold];
    NSMutableAttributedString *s = [[NSMutableAttributedString alloc]
        initWithString:[NSString stringWithFormat:@"%c", n.letter]
            attributes:@{NSFontAttributeName: big, NSForegroundColorAttributeName: fg}];
    if (n.accidental != 0) {
        [s appendAttributedString:[[NSAttributedString alloc]
                                      initWithString:n.accidental > 0 ? @"♯" : @"♭"
                                          attributes:@{
                                              NSFontAttributeName: small,
                                              NSForegroundColorAttributeName: fg,
                                              NSBaselineOffsetAttributeName: @(size * 0.38),
                                          }]];
    }
    [s appendAttributedString:[[NSAttributedString alloc]
                                  initWithString:[NSString stringWithFormat:@"%d", n.octave]
                                      attributes:@{NSFontAttributeName: small, NSForegroundColorAttributeName: fg}]];
    return s;
}

struct Layout {
    bool needle = false;
    bool history = false;
    bool header = false;   // history alone: the current note on top
    CGRect needleRect = CGRectZero;
    CGRect historyRect = CGRectZero;
    CGRect plot = CGRectZero;   // the history's cents-against-time area
    CGRect headerRect = CGRectZero;
    CGPoint pivot = CGPointZero;
    CGFloat radius = 0;
};

// The note and its readouts inside the arc: sizes, and where the block
// starts and ends, measured up from the pivot.
struct NeedleText {
    CGFloat noteSize = 0, smallSize = 0, lineH = 0;
    CGFloat top = 0;      // pivot.y minus this is the block's top
    CGFloat bottom = 0;   // and its bottom
};

NeedleText needleText(CGFloat r, int lines) {
    NeedleText t;
    t.noteSize = std::clamp<CGFloat>(r * 0.34, 12, 96);
    t.smallSize = std::clamp<CGFloat>(r * 0.075, 9, 15);
    t.lineH = t.smallSize * 1.45;
    const CGFloat blockH = t.noteSize * 1.2 + lines * t.lineH;
    t.top = std::min(r * 0.56 + blockH / 2 - t.noteSize * 0.1, r - 18);
    t.bottom = t.top - blockH;
    return t;
}

// `textLines`: the readouts under the note (cents, frequency, settled).
Layout layoutFor(CGRect bounds, View view, HistorySide side, int textLines) {
    Layout L;
    const CGRect b = CGRectInset(bounds, 8, 6);
    if (b.size.width < 40 || b.size.height < 40) return L;
    L.needle = view != View::History;
    L.history = view != View::Needle;
    const bool beside = side == HistorySide::Left || side == HistorySide::Right;
    if (view == View::NeedleAndHistory) {
        if (beside ? bounds.size.width < kMinCombinedWidth : bounds.size.height < kMinCombinedHeight) {
            L.history = false;
        }
    }

    if (L.needle && L.history) {
        if (beside) {
            const CGFloat needleW = std::round(b.size.width * kNeedleShareBeside);
            const CGFloat historyW = b.size.width - needleW - kCombinedGap;
            const bool historyFirst = side == HistorySide::Left;
            const CGFloat needleX = historyFirst ? b.origin.x + historyW + kCombinedGap : b.origin.x;
            const CGFloat historyX = historyFirst ? b.origin.x : b.origin.x + needleW + kCombinedGap;
            L.needleRect = CGRectMake(needleX, b.origin.y, needleW, b.size.height);
            L.historyRect = CGRectMake(historyX, b.origin.y, historyW, b.size.height);
        } else {
            const CGFloat needleH = std::round(b.size.height * kNeedleShareStacked);
            const CGFloat historyH = b.size.height - needleH - kCombinedGap;
            const bool historyFirst = side == HistorySide::Above;
            const CGFloat needleY = historyFirst ? b.origin.y + historyH + kCombinedGap : b.origin.y;
            const CGFloat historyY = historyFirst ? b.origin.y : b.origin.y + needleH + kCombinedGap;
            L.needleRect = CGRectMake(b.origin.x, needleY, b.size.width, needleH);
            L.historyRect = CGRectMake(b.origin.x, historyY, b.size.width, historyH);
        }
    } else if (L.needle) {
        L.needleRect = b;
    } else {
        L.header = true;
        L.headerRect = CGRectMake(b.origin.x, b.origin.y, b.size.width, kHeaderHeight);
        L.historyRect = CGRectMake(b.origin.x, b.origin.y + kHeaderHeight + 4, b.size.width,
                                   b.size.height - kHeaderHeight - 4);
    }

    if (L.needle) {
        const CGRect r = L.needleRect;
        // What the gauge draws: from the labels above the arc down to the
        // lowest of the arc's ends, the needle's inner end and the last
        // readout. The pivot itself draws nothing, so the room under the
        // text is not kept: in a short area the arc grows into it, and the
        // pivot may lie below the area's edge.
        const auto below = [textLines](CGFloat rad) {
            return std::min({rad * std::cos(kArcAngle), rad * kNeedleInner * std::cos(kArcAngle),
                             needleText(rad, textLines).bottom});
        };
        const auto drawnHeight = [&below](CGFloat rad) { return rad + kArcLabelRoom - below(rad); };
        // As large as the width allows (room beside the arc for its labels),
        // then as large as fits the height.
        const CGFloat byWidth = (r.size.width / 2 - 24) / std::sin(kArcAngle);
        CGFloat lo = 10, hi = std::max<CGFloat>(10, byWidth);
        if (drawnHeight(hi) > r.size.height) {
            for (int i = 0; i < 24; ++i) {
                const CGFloat mid = (lo + hi) / 2;
                (drawnHeight(mid) <= r.size.height ? lo : hi) = mid;
            }
            hi = lo;
        }
        L.radius = std::floor(hi);
        // Centred in its area.
        const CGFloat above = L.radius + kArcLabelRoom;
        const CGFloat pivotY = std::round(CGRectGetMidY(r) + (above + below(L.radius)) / 2);
        L.pivot = CGPointMake(CGRectGetMidX(r), std::max(pivotY, CGRectGetMinY(r) + above));
    }
    if (L.history) {
        const CGRect h = L.historyRect;
        L.plot = CGRectMake(h.origin.x + kHistoryLeft, h.origin.y + kHistoryTop, h.size.width - kHistoryLeft - 4,
                            h.size.height - kHistoryTop - 2);
        if (L.plot.size.width < 20 || L.plot.size.height < 20) L.history = false;
    }
    return L;
}

// A point on the needle's arc: `cents` along it, `r` from the pivot.
CGPoint arcPoint(const Layout &L, double cents, CGFloat r) {
    const double a = std::clamp(cents, -kRange, kRange) / kRange * kArcAngle;
    return CGPointMake(L.pivot.x + r * std::sin(a), L.pivot.y - r * std::cos(a));
}

// The band between radii r0 and r1 from `from` to `to` cents.
void addArcBand(CGContextRef ctx, const Layout &L, double from, double to, CGFloat r0, CGFloat r1) {
    constexpr int kSteps = 32;
    for (int i = 0; i <= kSteps; ++i) {
        const CGPoint p = arcPoint(L, from + (to - from) * i / kSteps, r1);
        if (i == 0) CGContextMoveToPoint(ctx, p.x, p.y);
        else CGContextAddLineToPoint(ctx, p.x, p.y);
    }
    for (int i = kSteps; i >= 0; --i) {
        const CGPoint p = arcPoint(L, from + (to - from) * i / kSteps, r0);
        CGContextAddLineToPoint(ctx, p.x, p.y);
    }
    CGContextClosePath(ctx);
}

CGFloat historyY(const Layout &L, double cents) {
    const double c = std::clamp(cents, -kRange, kRange);
    return CGRectGetMidY(L.plot) - static_cast<CGFloat>(c / kRange) * L.plot.size.height / 2;
}

} // namespace

// Transparent view over the tuner for what changes every frame.
@interface KathosTunerLiveView : NSView
@property (nonatomic, copy, nullable) void (^drawHandler)(void);
@end

@implementation KathosTunerLiveView
- (BOOL)isFlipped { return YES; }
- (BOOL)isOpaque { return NO; }
- (NSView *)hitTest:(NSPoint)point { return nil; }   // clicks go to the tuner view
- (void)drawRect:(NSRect)dirtyRect {
    if (self.drawHandler) self.drawHandler();
}
@end

// The view draws what only changes with the settings or the size (scales,
// grid, labels); the live view above it the needle, the note and the line.
@implementation KathosTunerView {
    TunerSettings _settings;
    const uint32_t *_colors;   // _settings.light or .dark
    KathosTunerLiveView *_liveView;
}

- (instancetype)initWithFrame:(NSRect)frameRect {
    self = [super initWithFrame:frameRect];
    if (self) {
        self.wantsLayer = YES;
        self.layerContentsRedrawPolicy = NSViewLayerContentsRedrawOnSetNeedsDisplay;
        _liveView = [[KathosTunerLiveView alloc] initWithFrame:self.bounds];
        _liveView.autoresizingMask = NSViewWidthSizable | NSViewHeightSizable;
        _liveView.wantsLayer = YES;
        _liveView.layerContentsRedrawPolicy = NSViewLayerContentsRedrawOnSetNeedsDisplay;
        __weak KathosTunerView *weakSelf = self;
        _liveView.drawHandler = ^{ [weakSelf drawLive]; };
        [self addSubview:_liveView];
        [self reloadDisplay];
    }
    return self;
}

- (BOOL)isFlipped { return YES; }
- (BOOL)isOpaque { return NO; }

- (void)applySettings:(const TunerSettings &)settings {
    _settings = settings.sanitized();
    [self reloadDisplay];
}

- (void)reloadDisplay {
    _colors = [self isDarkAppearance] ? _settings.dark : _settings.light;
    [self setNeedsDisplay:YES];
    [_liveView setNeedsDisplay:YES];
}

- (void)refresh {
    [_liveView setNeedsDisplay:YES];
}

- (void)setFrameSize:(NSSize)newSize {
    [super setFrameSize:newSize];
    [self setNeedsDisplay:YES];
    [_liveView setNeedsDisplay:YES];
}

- (void)viewDidChangeEffectiveAppearance {
    [super viewDidChangeEffectiveAppearance];
    [self reloadDisplay];
}

- (Layout)currentLayout {
    const int lines = 1 + (_settings.showHz ? 1 : 0) + (_settings.showSettled ? 1 : 0);
    return layoutFor(self.bounds, static_cast<View>(_settings.view), static_cast<HistorySide>(_settings.historySide),
                     lines);
}

#pragma mark - Still parts

- (void)drawRect:(NSRect)dirtyRect {
    CGContextRef ctx = [[NSGraphicsContext currentContext] CGContext];
    [color(_colors[ColorBackground]) setFill];
    NSRectFill(self.bounds);
    const Layout L = [self currentLayout];
    if (L.needle) [self drawScale:L context:ctx];
    if (L.history) [self drawGrid:L context:ctx];
}

- (void)drawScale:(const Layout &)L context:(CGContextRef)ctx {
    const CGFloat r = L.radius;
    const uint32_t text = _colors[ColorText];

    // The in-tune zone.
    const double tol = _settings.toleranceCents;
    addArcBand(ctx, L, -tol, tol, r - 12, r);
    CGContextSetFillColorWithColor(ctx, color(_colors[ColorInTune], 0.28).CGColor);
    CGContextFillPath(ctx);

    // The arc and its ticks: every 5 cents, longer at 0 and every 25.
    CGContextSetLineCap(ctx, kCGLineCapButt);
    for (int c = -50; c <= 50; c += 5) {
        const bool major = c % 25 == 0;
        const CGFloat len = c == 0 ? 16 : major ? 11 : (c % 10 == 0 ? 7 : 4);
        const CGPoint a = arcPoint(L, c, r);
        const CGPoint b = arcPoint(L, c, r - len);
        CGContextSetStrokeColorWithColor(ctx, color(text, major ? 0.75 : 0.4).CGColor);
        CGContextSetLineWidth(ctx, c == 0 ? 2.0 : major ? 1.5 : 1.0);
        CGContextMoveToPoint(ctx, a.x, a.y);
        CGContextAddLineToPoint(ctx, b.x, b.y);
        CGContextStrokePath(ctx);
    }
    CGContextSetStrokeColorWithColor(ctx, color(text, 0.3).CGColor);
    CGContextSetLineWidth(ctx, 1.0);
    for (int i = 0; i <= 64; ++i) {
        const CGPoint p = arcPoint(L, -kRange + 2 * kRange * i / 64, r);
        if (i == 0) CGContextMoveToPoint(ctx, p.x, p.y);
        else CGContextAddLineToPoint(ctx, p.x, p.y);
    }
    CGContextStrokePath(ctx);

    // Labels outside the settled mark (which sits just outside the arc).
    NSFont *font = monoFont(9);
    NSColor *labelColor = color(text, 0.6);
    for (int c : {-50, -25, 0, 25, 50}) {
        const CGPoint p = arcPoint(L, c, r + 15);
        NSString *label = c == 0 ? @"0" : [NSString stringWithFormat:@"%@%d", c > 0 ? @"+" : @"−", std::abs(c)];
        drawText(label, CGRectMake(p.x - 16, p.y - 7, 32, 14), font, labelColor);
    }

    // A4's frequency, bottom left.
    NSString *ref = [NSString stringWithFormat:@"A4 = %g Hz", _settings.referenceHz()];
    drawText(ref, CGRectMake(L.needleRect.origin.x, CGRectGetMaxY(L.needleRect) - 14, 90, 14), monoFont(9),
             color(text, 0.45), Align::Left);
}

- (void)drawGrid:(const Layout &)L context:(CGContextRef)ctx {
    const CGRect p = L.plot;
    const uint32_t text = _colors[ColorText];

    const double tol = _settings.toleranceCents;
    CGContextSetFillColorWithColor(ctx, color(_colors[ColorInTune], 0.16).CGColor);
    CGContextFillRect(ctx, CGRectMake(p.origin.x, historyY(L, tol), p.size.width,
                                      historyY(L, -tol) - historyY(L, tol)));

    CGContextSetLineWidth(ctx, 1.0);
    for (int c : {-50, -25, 0, 25, 50}) {
        const CGFloat y = std::round(historyY(L, c)) + 0.5;
        CGContextSetStrokeColorWithColor(ctx, color(text, c == 0 ? 0.35 : 0.14).CGColor);
        if (std::abs(c) == 25) {
            const CGFloat dash[] = {3, 3};
            CGContextSetLineDash(ctx, 0, dash, 2);
        }
        CGContextMoveToPoint(ctx, p.origin.x, y);
        CGContextAddLineToPoint(ctx, CGRectGetMaxX(p), y);
        CGContextStrokePath(ctx);
        CGContextSetLineDash(ctx, 0, nullptr, 0);
        NSString *label = c == 0 ? @"0" : [NSString stringWithFormat:@"%@%d", c > 0 ? @"+" : @"−", std::abs(c)];
        drawText(label, CGRectMake(L.historyRect.origin.x, y - 7, kHistoryLeft - 5, 14), monoFont(8.5),
                 color(text, 0.5), Align::Right);
    }
    NSString *span = [NSString stringWithFormat:@"%d s", _settings.historySeconds];
    drawText(span, CGRectMake(L.historyRect.origin.x, L.historyRect.origin.y, kHistoryLeft - 5, kHistoryTop - 2),
             monoFont(8.5), color(text, 0.4), Align::Right);
}

#pragma mark - Live parts

- (void)drawLive {
    if (!_engine) return;
    CGContextRef ctx = [[NSGraphicsContext currentContext] CGContext];
    const Layout L = [self currentLayout];
    const Snapshot snap = _engine->snapshot();
    if (L.needle) [self drawNeedle:L snapshot:snap context:ctx];
    if (L.header) [self drawHeader:L snapshot:snap];
    if (L.history) [self drawHistory:L now:snap.time context:ctx];
}

- (bool)inTune:(double)cents {
    return std::fabs(cents) <= _settings.toleranceCents;
}

- (void)drawNeedle:(const Layout &)L snapshot:(const Snapshot &)snap context:(CGContextRef)ctx {
    const CGFloat r = L.radius;
    const uint32_t text = _colors[ColorText];
    const bool tuned = snap.hasNote && [self inTune:snap.cents];
    const uint32_t needleColor = tuned ? _colors[ColorInTune] : _colors[ColorOff];
    // A note that stopped stays in place, dimmed.
    const CGFloat alpha = !snap.hasNote ? 0.0 : snap.active ? 1.0 : 0.35;

    if (snap.hasNote && _settings.showSettled && snap.hasSettled) {
        // The settled value: a small mark just outside the arc.
        const CGPoint tip = arcPoint(L, snap.settledCents, r + 1);
        const CGPoint left = arcPoint(L, snap.settledCents - 2.2, r + 8);
        const CGPoint right = arcPoint(L, snap.settledCents + 2.2, r + 8);
        CGContextMoveToPoint(ctx, tip.x, tip.y);
        CGContextAddLineToPoint(ctx, left.x, left.y);
        CGContextAddLineToPoint(ctx, right.x, right.y);
        CGContextClosePath(ctx);
        CGContextSetFillColorWithColor(ctx, color(text, 0.85 * std::max<CGFloat>(alpha, 0.35)).CGColor);
        CGContextFillPath(ctx);
    }

    if (alpha > 0) {
        const CGPoint a = arcPoint(L, snap.cents, r * kNeedleInner);
        const CGPoint b = arcPoint(L, snap.cents, r + 3);
        CGContextSetStrokeColorWithColor(ctx, color(needleColor, alpha).CGColor);
        CGContextSetLineWidth(ctx, std::max<CGFloat>(2.0, r / 60));
        CGContextSetLineCap(ctx, kCGLineCapRound);
        CGContextMoveToPoint(ctx, a.x, a.y);
        CGContextAddLineToPoint(ctx, b.x, b.y);
        CGContextStrokePath(ctx);
    }

    // The note inside the arc, the readouts under it.
    const CGFloat innerW = r * 1.1;
    const int lines = 1 + (_settings.showHz ? 1 : 0) + (_settings.showSettled ? 1 : 0);
    const NeedleText t = needleText(r, lines);
    const CGFloat noteSize = t.noteSize;
    const CGFloat smallSize = t.smallSize;
    const CGFloat lineH = t.lineH;
    CGFloat y = L.pivot.y - t.top;

    NSColor *noteColor = !snap.hasNote ? color(text, 0.25)
                                       : color(tuned ? _colors[ColorInTune] : text, snap.active ? 1.0 : 0.45);
    if (snap.hasNote) {
        NSAttributedString *name =
            noteText(snap.note, static_cast<kathos::pitch::Accidentals>(_settings.accidentals), noteSize, noteColor);
        NSSize sz = name.size;
        if (sz.width > innerW && sz.width > 0) {
            name = noteText(snap.note, static_cast<kathos::pitch::Accidentals>(_settings.accidentals),
                            noteSize * innerW / sz.width, noteColor);
            sz = name.size;
        }
        [name drawAtPoint:NSMakePoint(L.pivot.x - sz.width / 2, y)];
    } else {
        drawText(@"–", CGRectMake(L.pivot.x - innerW / 2, y, innerW, noteSize * 1.2),
                 [NSFont systemFontOfSize:noteSize weight:NSFontWeightSemibold], noteColor);
    }
    y += noteSize * 1.2;

    const CGRect line = CGRectMake(L.pivot.x - innerW / 2, y, innerW, lineH);
    NSColor *readout = color(text, snap.active ? 0.9 : 0.4);
    if (snap.hasNote) {
        drawText(centsText(snap.cents), line, monoFont(smallSize * 1.15, NSFontWeightSemibold),
                 color(tuned ? _colors[ColorInTune] : text, snap.active ? 1.0 : 0.45));
    }
    CGRect next = CGRectOffset(line, 0, lineH);
    if (_settings.showHz) {
        if (snap.hasNote) drawText(hzText(snap.hz), next, monoFont(smallSize), color(text, snap.active ? 0.6 : 0.3));
        next = CGRectOffset(next, 0, lineH);
    }
    if (_settings.showSettled && snap.hasNote && snap.hasSettled) {
        drawText([@"settled " stringByAppendingString:centsText(snap.settledCents, false)], next, monoFont(smallSize),
                 readout);
    }
}

- (void)drawHeader:(const Layout &)L snapshot:(const Snapshot &)snap {
    const uint32_t text = _colors[ColorText];
    const CGRect h = L.headerRect;
    if (!snap.hasNote) {
        drawText(@"–", CGRectMake(h.origin.x, h.origin.y, 40, h.size.height),
                 [NSFont systemFontOfSize:20 weight:NSFontWeightSemibold], color(text, 0.25), Align::Left);
        return;
    }
    const bool tuned = [self inTune:snap.cents];
    const CGFloat a = snap.active ? 1.0 : 0.45;
    NSAttributedString *name = noteText(snap.note, static_cast<kathos::pitch::Accidentals>(_settings.accidentals), 22,
                                        color(tuned ? _colors[ColorInTune] : text, a));
    const NSSize sz = name.size;
    [name drawAtPoint:NSMakePoint(h.origin.x + 2, h.origin.y + (h.size.height - sz.height) / 2)];
    CGFloat x = h.origin.x + sz.width + 14;
    drawText(centsText(snap.cents), CGRectMake(x, h.origin.y, 70, h.size.height), monoFont(13, NSFontWeightSemibold),
             color(tuned ? _colors[ColorInTune] : text, a), Align::Left);
    x += 74;
    if (_settings.showHz) {
        drawText(hzText(snap.hz), CGRectMake(x, h.origin.y, 84, h.size.height), monoFont(11), color(text, 0.6 * a),
                 Align::Left);
        x += 88;
    }
    if (_settings.showSettled && snap.hasSettled) {
        drawText([@"settled " stringByAppendingString:centsText(snap.settledCents, false)],
                 CGRectMake(x, h.origin.y, 100, h.size.height), monoFont(11), color(text, 0.8 * a), Align::Left);
    }
}

- (void)drawHistory:(const Layout &)L now:(double)now context:(CGContextRef)ctx {
    const CGRect p = L.plot;
    const double span = _settings.historySeconds;
    const double oldest = now - span;
    const auto xAt = [&](double t) { return CGRectGetMaxX(p) - static_cast<CGFloat>((now - t) / span) * p.size.width; };
    const uint32_t text = _colors[ColorText];

    CGContextSaveGState(ctx);
    CGContextClipToRect(ctx, CGRectInset(p, -1, -3));

    // Each note's settled value, dashed, from the end of its attack on.
    if (_settings.showSettled) {
        const CGFloat dash[] = {2, 3};
        CGContextSetLineDash(ctx, 0, dash, 2);
        CGContextSetLineWidth(ctx, 1.0);
        CGContextSetStrokeColorWithColor(ctx, color(text, 0.55).CGColor);
        for (const Segment &s : _engine->segments()) {
            if (!s.hasSettled || s.end < oldest) continue;
            const CGFloat x0 = xAt(std::max(oldest, s.start + TunerEngine::kAttackSeconds));
            const CGFloat x1 = xAt(s.end);
            if (x1 - x0 < 2) continue;
            const CGFloat y = std::round(historyY(L, s.settledCents)) + 0.5;
            CGContextMoveToPoint(ctx, x0, y);
            CGContextAddLineToPoint(ctx, x1, y);
        }
        CGContextStrokePath(ctx);
        CGContextSetLineDash(ctx, 0, nullptr, 0);
    }

    // The pitch: runs of one colour, broken at gaps and note changes.
    CGContextSetLineWidth(ctx, 1.6);
    CGContextSetLineJoin(ctx, kCGLineJoinRound);
    CGContextSetLineCap(ctx, kCGLineCapRound);
    bool open = false;   // a path is being built
    bool runTuned = false;
    CGPoint last = CGPointZero;
    double lastTime = 0;
    uint32_t lastSegment = 0;
    const auto stroke = [&] {
        if (!open) return;
        CGContextSetStrokeColorWithColor(ctx, color(runTuned ? _colors[ColorInTune] : _colors[ColorOff]).CGColor);
        CGContextStrokePath(ctx);
        open = false;
    };
    for (const Reading &r : _engine->history()) {
        if (r.time < oldest) continue;
        if (!r.voiced()) continue;
        const CGPoint pt = CGPointMake(xAt(r.time), historyY(L, r.cents));
        const bool tuned = [self inTune:r.cents];
        const bool joined = lastSegment == r.segment && r.time - lastTime <= kMaxGapSeconds;
        if (joined && open && tuned == runTuned) {
            // Thin out points closer than half a pixel.
            if (std::fabs(pt.x - last.x) >= 0.5 || std::fabs(pt.y - last.y) >= 1.0) {
                CGContextAddLineToPoint(ctx, pt.x, pt.y);
                last = pt;
            }
        } else {
            stroke();
            CGContextBeginPath(ctx);
            CGContextMoveToPoint(ctx, joined ? last.x : pt.x, joined ? last.y : pt.y);
            CGContextAddLineToPoint(ctx, pt.x, pt.y);
            open = true;
            runTuned = tuned;
            last = pt;
        }
        lastTime = r.time;
        lastSegment = r.segment;
    }
    stroke();
    CGContextRestoreGState(ctx);

    // Note names (and settled values) above where each note starts. A label
    // that would run into the next note's drops its value, then itself.
    NSFont *font = monoFont(9, NSFontWeightSemibold);
    NSDictionary *attrs = @{NSFontAttributeName: font};
    const auto accidentals = static_cast<kathos::pitch::Accidentals>(_settings.accidentals);
    const auto &segments = _engine->segments();
    CGFloat lastRight = -CGFLOAT_MAX;
    for (size_t i = 0; i < segments.size(); ++i) {
        const Segment &s = segments[i];
        if (s.end < oldest || s.end - s.start < kMinLabelledSeconds) continue;
        const CGFloat x = std::max(xAt(s.start), p.origin.x);
        if (x < lastRight + 6) continue;
        // Room up to where the next labelled note starts.
        CGFloat limit = CGRectGetMaxX(p);
        for (size_t j = i + 1; j < segments.size(); ++j) {
            if (segments[j].end - segments[j].start >= kMinLabelledSeconds) {
                limit = std::min(limit, xAt(segments[j].start) - 6);
                break;
            }
        }
        NSString *label = plainNoteName(s.note, accidentals);
        if (_settings.showSettled && s.hasSettled) {
            NSString *full = [NSString stringWithFormat:@"%@ %@", label, centsText(s.settledCents, false)];
            if (x + [full sizeWithAttributes:attrs].width <= limit) label = full;
        }
        const CGFloat w = [label sizeWithAttributes:attrs].width;
        if (x + w > CGRectGetMaxX(p) || x + w > limit + 2) continue;
        const bool tuned = s.hasSettled && [self inTune:s.settledCents];
        drawText(label, CGRectMake(x, L.historyRect.origin.y, w + 1, kHistoryTop - 2), font,
                 color(tuned ? _colors[ColorInTune] : text, 0.85), Align::Left);
        lastRight = x + w;
    }
}

@end
