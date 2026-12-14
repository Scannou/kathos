//
//  TunerView.mm
//  kathos-render
//

#import "kathos/render/TunerView.h"

#import "kathos/render/AutoTag.h"
#import "kathos/render/ThemeColor.h"

#include <kathos/pitch/Notes.h>
#include <kathos/tuner/TunerScale.h>

#include <optional>

#include <algorithm>
#include <cmath>
#include <set>
#include <vector>

namespace {

using namespace kathos::tuner;

constexpr double kPi = 3.14159265358979323846;
// Room above the arc for its labels.
constexpr CGFloat kArcLabelRoom = 22.0;
// The needle covers the outer part of the radius, from this share out past
// the arc; the note's name sits below it (its top at kNoteTop of the
// radius), so the two never meet. The readouts may run on below the pivot,
// which draws nothing.
constexpr CGFloat kNeedleInner = 0.5;
constexpr CGFloat kNoteTop = 0.46;
// The in-tune zone stays a little see-through, so the needle (the same
// colour) shows over it.

// In tune: within the tolerance to enter, and this much more to leave, so
// the colour does not flicker at the edge.
constexpr double kInTuneHysteresisCents = 1.0;
// The 0 zone on the arc, drawn brighter while in tune.
constexpr CGFloat kZoneAlpha = 0.28;
constexpr CGFloat kZoneInTuneAlpha = 0.5;
// The arc runs from -50 cents to +50 over +-kArcDegrees (TunerScale.h).
// The furthest the needle goes (the sticky zone's end): its room beside the
// arc is kept always, so the arc does not resize when the zone appears.
const double kMaxAngle = maxNeedleDegrees() * kPi / 180.0;
// Neighbouring notes beside the big one: their size relative to it, how far
// out their middles sit (share of the radius: far enough that the needle in
// the sticky zone passes above them), and the dimmed text level.
constexpr CGFloat kNeighbourSize = 0.3;
// Half the settled mark's width, degrees (2.2 cents on the linear scale).
constexpr double kSettledMarkDegrees = 2.2 * kArcDegrees / kScaleCents;
constexpr CGFloat kNeighbourOffset = 0.68;
constexpr CGFloat kNeighbourDim = 0.35;
constexpr double kRange = 50.0;   // cents either side

// Below this height (history above or below) or width (history beside it)
// the combined view shows the needle alone.
constexpr CGFloat kMinCombinedHeight = 220.0;
constexpr CGFloat kMinCombinedWidth = 380.0;
// Lined up with a Spectrogram's time axis (Kathos Suite): the least the
// history's plot and the needle beside it may take, else it stays as set.
constexpr CGFloat kMinLinkedPlotWidth = 80.0;
constexpr CGFloat kMinLinkedNeedleWidth = 200.0;
// The most a lined-up history can show: what the engine keeps.
constexpr double kMaxLinkedSeconds = 30.0;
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
// The settled-value lines in the history: secondary to the trace, but
// clearly there.
constexpr CGFloat kSettledLineWidth = 1.3;
constexpr CGFloat kSettledLineAlpha = 0.8;
// The history's line breaks where consecutive readings (10 ms apart) jump
// more than this: a note's attack sweeping in from far off draws a near
// vertical line that says nothing. Vibrato of +-40 cents moves at most
// 14 cents a reading.
constexpr double kMaxStepCents = 20.0;
// Steeper than this (cents a reading, averaged over kSteepReadings so a
// glide whose steps wobble stays one glide) the line is a glide or an
// attack: drawn faint and thin, so held pitch stands out. Vibrato stays
// mostly solid.
constexpr double kSteepStepCents = 6.0;
constexpr int kSteepReadings = 3;
constexpr CGFloat kSteepAlpha = 0.3;
constexpr CGFloat kSteepWidth = 1.0;
// How short a stretch, how few clear readings a note and how wide a glide
// the history still draws: HistoryRules, per the History detail setting.
// How far a note label's tick reaches into the plot.
constexpr CGFloat kLabelTickLength = 4.0;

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
    // Text size (TunerSettings::textSize) relative to the default, and the
    // room the history's labels take with it.
    CGFloat scale = 1;
    CGFloat historyLeft = kHistoryLeft;
    CGFloat historyTop = kHistoryTop;
    CGFloat headerHeight = kHeaderHeight;
    NeedleScale needleScale = NeedleScale::Linear;
    double historyRange = kRange;   // cents either side: +-50, or +-75 while extended
    double historySeconds = 10;     // across the plot
    bool linked = false;            // plot and speed follow a Spectrogram's (labels right of the plot)
};

// A Spectrogram's time axis to line the history up with: the plot's left and
// right edges in this view's coordinates, and its speed.
struct TimeAxis {
    CGFloat left = 0, right = 0;
    double pointsPerSecond = 0;
};

// The note and its readouts inside the arc: sizes, and where the block
// starts and ends, measured up from the pivot.
struct NeedleText {
    CGFloat noteSize = 0, smallSize = 0, lineH = 0;
    CGFloat top = 0;      // pivot.y minus this is the block's top
    CGFloat bottom = 0;   // and its bottom
};

NeedleText needleText(CGFloat r, int lines, CGFloat scale) {
    NeedleText t;
    t.noteSize = std::clamp<CGFloat>(r * 0.32, 12, 96);
    t.smallSize = std::clamp<CGFloat>(r * 0.075, 9, 15) * scale;
    t.lineH = t.smallSize * 1.45;
    t.top = r * kNoteTop;
    t.bottom = t.top - (t.noteSize * 1.2 + lines * t.lineH);
    return t;
}

// `textLines`: the readouts under the note (cents, frequency, settled).
Layout layoutFor(CGRect bounds, View view, HistorySide side, int textLines, CGFloat scale, NeedleScale needleScale,
                 double historyRange, double historySeconds, std::optional<TimeAxis> axis) {
    Layout L;
    L.scale = scale;
    L.needleScale = needleScale;
    L.historyRange = historyRange;
    L.historySeconds = historySeconds;
    L.historyLeft = std::round(kHistoryLeft * scale);
    L.historyTop = std::round(kHistoryTop * scale);
    L.headerHeight = std::round(kHeaderHeight * scale);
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
        L.headerRect = CGRectMake(b.origin.x, b.origin.y, b.size.width, L.headerHeight);
        L.historyRect = CGRectMake(b.origin.x, b.origin.y + L.headerHeight + 4, b.size.width,
                                   b.size.height - L.headerHeight - 4);
    }

    // Lined up with a Spectrogram above or below: the plot takes its edges,
    // the cents labels go right of it, and beside the needle the needle takes
    // what is left on its side. Only where that all fits.
    if (L.history && axis && axis->pointsPerSecond > 0) {
        const CGFloat labels = L.historyLeft;
        // The view's own edges, not the inset ones: the Spectrogram's plot
        // runs right to its panel's edge.
        const CGFloat x0 = std::max(axis->left, CGRectGetMinX(bounds));
        const CGFloat x1 = std::min(axis->right, CGRectGetMaxX(bounds) - labels);
        CGRect history = L.historyRect;
        CGRect needle = L.needleRect;
        bool fits = x1 - x0 >= kMinLinkedPlotWidth && std::fabs(x0 - axis->left) < 1 && std::fabs(x1 - axis->right) < 1;
        if (fits) {
            history.origin.x = x0;
            history.size.width = x1 + labels - x0;
            if (L.needle && beside) {
                if (side == HistorySide::Left) {
                    const CGFloat nx = CGRectGetMaxX(history) + kCombinedGap;
                    needle = CGRectMake(nx, b.origin.y, CGRectGetMaxX(b) - nx, b.size.height);
                } else {
                    needle = CGRectMake(b.origin.x, b.origin.y, x0 - kCombinedGap - b.origin.x, b.size.height);
                }
                fits = needle.size.width >= kMinLinkedNeedleWidth;
            }
        }
        if (fits) {
            L.linked = true;
            L.historyRect = history;
            L.needleRect = needle;
            if (L.header) L.headerRect = CGRectMake(history.origin.x, L.headerRect.origin.y, history.size.width, L.headerRect.size.height);
            L.historySeconds = std::min(kMaxLinkedSeconds, (x1 - x0) / axis->pointsPerSecond);
        }
    }

    if (L.needle) {
        const CGRect r = L.needleRect;
        // What the gauge draws: from the labels above the arc down to the
        // lowest of the arc's ends, the needle's inner end and the last
        // readout. The pivot itself draws nothing, so the room under the
        // text is not kept: in a short area the arc grows into it, and the
        // pivot may lie below the area's edge.
        const auto below = [textLines, scale](CGFloat rad) {
            return std::min(rad * std::cos(kMaxAngle), needleText(rad, textLines, scale).bottom);
        };
        const CGFloat labelRoom = kArcLabelRoom * scale;
        const auto drawnHeight = [&below, labelRoom](CGFloat rad) { return rad + labelRoom - below(rad); };
        // As large as the width allows (room beside the arc for its labels),
        // then as large as fits the height.
        const CGFloat byWidth = (r.size.width / 2 - 24 * scale) / std::sin(kMaxAngle);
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
        const CGFloat above = L.radius + labelRoom;
        const CGFloat pivotY = std::round(CGRectGetMidY(r) + (above + below(L.radius)) / 2);
        L.pivot = CGPointMake(CGRectGetMidX(r), std::max(pivotY, CGRectGetMinY(r) + above));
    }
    if (L.history) {
        const CGRect h = L.historyRect;
        L.plot = L.linked ? CGRectMake(h.origin.x, h.origin.y + L.historyTop, h.size.width - L.historyLeft,
                                       h.size.height - L.historyTop - 2)
                          : CGRectMake(h.origin.x + L.historyLeft, h.origin.y + L.historyTop,
                                       h.size.width - L.historyLeft - 4, h.size.height - L.historyTop - 2);
        if (L.plot.size.width < 20 || L.plot.size.height < 20) L.history = false;
    }
    return L;
}

// A point on the needle's arc: `cents` along it, `r` from the pivot.
// Through needleDegrees: the linear or fine scale, and the sticky zone.
// A point `degrees` from straight up, `r` from the pivot.
CGPoint anglePoint(const Layout &L, double degrees, CGFloat r) {
    const double a = degrees * kPi / 180.0;
    return CGPointMake(L.pivot.x + r * std::sin(a), L.pivot.y - r * std::cos(a));
}

CGPoint arcPoint(const Layout &L, double cents, CGFloat r) {
    return anglePoint(L, needleDegrees(cents, L.needleScale), r);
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
    const double c = std::clamp(cents, -L.historyRange, L.historyRange);
    return CGRectGetMidY(L.plot) - static_cast<CGFloat>(c / L.historyRange) * L.plot.size.height / 2;
}

NSString *signedCents(int c) {
    return c == 0 ? @"0" : [NSString stringWithFormat:@"%@%d", c > 0 ? @"+" : @"\u2212", std::abs(c)];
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
    bool _needleTuned;         // in tune, with hysteresis (kInTuneHysteresisCents)
    HistoryRange _historyRange;
    bool _drawnBeyond;         // a note drawn in the history settled beyond +-50 (as last drawn)
    std::optional<TimeAxis> _lastAxis;   // the lined-up Spectrogram's, as last drawn
    NSRect _scaleBadge;        // the LINEAR / FINE tag, for clicks; NSZeroRect when not drawn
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
    // A Spectrogram lined up with moved, resized or changed speed: the scale
    // and grid follow.
    const std::optional<TimeAxis> axis = [self timeAxis];
    const bool axisChanged = axis.has_value() != _lastAxis.has_value() ||
                             (axis && (axis->left != _lastAxis->left || axis->right != _lastAxis->right ||
                                       axis->pointsPerSecond != _lastAxis->pointsPerSecond));
    if (axisChanged) {
        _lastAxis = axis;
        [self setNeedsDisplay:YES];
    }
    // The history's range (Auto): wider while a note drawn in it settles
    // beyond +-50. Only drawn ones: on dense material a note can be labelled
    // by the engine yet hold no line, and widening for it shows nothing.
    if (_engine) {
        const bool changed = _historyRange.update(_drawnBeyond, _engine->time());
        if (changed && static_cast<HistoryScale>(_settings.historyScale) == HistoryScale::Auto) [self setNeedsDisplay:YES];
    }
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
    return layoutFor(self.bounds, static_cast<View>(_settings.view), static_cast<HistorySide>(_settings.historySide),
                     [self needleLines], _settings.textSize / 10.0, static_cast<NeedleScale>(_settings.needleScale),
                     historyRangeCents(static_cast<HistoryScale>(_settings.historyScale), _historyRange),
                     _settings.historySeconds, [self timeAxis]);
}

// The Spectrogram's time axis to line up with, in this view's coordinates.
- (std::optional<TimeAxis>)timeAxis {
    id<KathosTimeAxisSource> source = self.timeAxisSource;
    if (!source || !self.window) return std::nullopt;
    const NSRect plot = [source timeAxisPlotInWindow];
    if (NSIsEmptyRect(plot)) return std::nullopt;
    const NSRect mine = [self convertRect:plot fromView:nil];
    return TimeAxis{std::round(NSMinX(mine)), std::round(NSMaxX(mine)), [source timeAxisPointsPerSecond]};
}

- (double)historySpanSeconds {
    return [self currentLayout].historySeconds;
}

// Readout lines under the note: the values (main, then the other), then
// the frequency and A4's.
- (int)needleLines {
    return 2;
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
    CGContextSetFillColorWithColor(ctx, color(_colors[ColorInTune], kZoneAlpha).CGColor);
    CGContextFillPath(ctx);

    // The arc and its ticks. Linear: every 5 cents, longer at 0 and every 25.
    // Fine: every cent within +-10, every 5 beyond, longer at 0, 10 and 25.
    const bool fine = L.needleScale == NeedleScale::Fine;
    const auto labelled = [fine](int c) { return c == 0 || std::abs(c) == 25 || std::abs(c) == 50 || (fine && std::abs(c) == 10); };
    CGContextSetLineCap(ctx, kCGLineCapButt);
    for (int c = -50; c <= 50; ++c) {
        if (c % 5 != 0 && !(fine && std::abs(c) <= 10)) continue;
        const bool major = labelled(c);
        const CGFloat len = c == 0 ? 16 : major ? 11 : (c % 5 == 0 ? (c % 10 == 0 ? 7 : 5) : 4);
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
    for (int i = 0; i <= 128; ++i) {
        const CGPoint p = arcPoint(L, -kRange + 2 * kRange * i / 128, r);
        if (i == 0) CGContextMoveToPoint(ctx, p.x, p.y);
        else CGContextAddLineToPoint(ctx, p.x, p.y);
    }
    CGContextStrokePath(ctx);

    // Labels outside the settled mark (which sits just outside the arc).
    NSFont *font = monoFont(9 * L.scale);
    NSColor *labelColor = color(text, 0.6);
    for (int c : {-50, -25, -10, 0, 10, 25, 50}) {
        if (!labelled(c)) continue;
        const CGPoint p = arcPoint(L, c, r + 8 + 7 * L.scale);
        drawText(signedCents(c), CGRectMake(p.x - 16 * L.scale, p.y - 7 * L.scale, 32 * L.scale, 14 * L.scale), font,
                 labelColor);
    }
}

- (void)drawGrid:(const Layout &)L context:(CGContextRef)ctx {
    const CGRect p = L.plot;
    const uint32_t text = _colors[ColorText];

    const double tol = _settings.toleranceCents;
    CGContextSetFillColorWithColor(ctx, color(_colors[ColorInTune], 0.16).CGColor);
    CGContextFillRect(ctx, CGRectMake(p.origin.x, historyY(L, tol), p.size.width,
                                      historyY(L, -tol) - historyY(L, tol)));

    // Extended (a note settled beyond +-50): +-75, the room past +-50 tinted
    // and +-50 dotted.
    const bool extended = L.historyRange > kRange;
    if (extended) {
        CGContextSetFillColorWithColor(ctx, color(text, 0.035).CGColor);
        CGContextFillRect(ctx, CGRectMake(p.origin.x, historyY(L, L.historyRange), p.size.width,
                                          historyY(L, kRange) - historyY(L, L.historyRange)));
        CGContextFillRect(ctx, CGRectMake(p.origin.x, historyY(L, -kRange), p.size.width,
                                          historyY(L, -L.historyRange) - historyY(L, -kRange)));
    }
    const int edge = static_cast<int>(std::lround(L.historyRange));
    std::vector<int> lines = {-50, -25, 0, 25, 50};
    if (extended) lines = {-edge, -50, -25, 0, 25, 50, edge};
    CGContextSetLineWidth(ctx, 1.0);
    for (int c : lines) {
        const CGFloat y = std::round(historyY(L, c)) + 0.5;
        CGContextSetStrokeColorWithColor(ctx, color(text, c == 0 ? 0.35 : std::abs(c) == 50 && extended ? 0.3 : 0.14).CGColor);
        if (std::abs(c) == 25) {
            const CGFloat dash[] = {3, 3};
            CGContextSetLineDash(ctx, 0, dash, 2);
        } else if (std::abs(c) == 50 && extended) {
            const CGFloat dot[] = {1, 3};
            CGContextSetLineDash(ctx, 0, dot, 2);
        }
        CGContextMoveToPoint(ctx, p.origin.x, y);
        CGContextAddLineToPoint(ctx, CGRectGetMaxX(p), y);
        CGContextStrokePath(ctx);
        CGContextSetLineDash(ctx, 0, nullptr, 0);
        // The edge labels sit inside the plot (below the top, above the
        // bottom), clear of the time span in the corner above.
        const CGFloat lh = 14 * L.scale;
        // In a short plot +-50 would crowd the +-75 labels: left out.
        if (extended && std::abs(c) == 50 && std::fabs(historyY(L, -L.historyRange) - historyY(L, -kRange)) < lh * 1.4) continue;
        const CGFloat labelY = c == edge ? y : c == -edge ? y - lh : y - lh / 2;
        const CGRect labelRect = L.linked ? CGRectMake(CGRectGetMaxX(p) + 9, labelY, L.historyLeft - 9, lh)
                                          : CGRectMake(L.historyRect.origin.x, labelY, L.historyLeft - 5, lh);
        drawText(signedCents(c), labelRect,
                 monoFont(8.5 * L.scale), color(text, 0.5), L.linked ? Align::Left : Align::Right);
    }
    const double seconds = L.historySeconds;
    NSString *span = std::fabs(seconds - std::round(seconds)) < 0.05
                         ? [NSString stringWithFormat:@"%d s", static_cast<int>(std::lround(seconds))]
                         : [NSString stringWithFormat:@"%.1f s", seconds];
    const CGRect spanRect = L.linked ? CGRectMake(CGRectGetMaxX(p) + 9, L.historyRect.origin.y, L.historyLeft - 9, L.historyTop - 2)
                                     : CGRectMake(L.historyRect.origin.x, L.historyRect.origin.y, L.historyLeft - 5, L.historyTop - 2);
    drawText(span, spanRect, monoFont(8.5 * L.scale), color(text, 0.4), L.linked ? Align::Left : Align::Right);
}

#pragma mark - Live parts

- (void)drawLive {
    if (!_engine) return;
    CGContextRef ctx = [[NSGraphicsContext currentContext] CGContext];
    const Layout L = [self currentLayout];
    const Snapshot snap = _engine->snapshot();
    if (L.needle) [self drawNeedle:L snapshot:snap context:ctx];
    if (L.header) [self drawHeader:L snapshot:snap];
    if (L.history) {
        [self drawHistory:L now:snap.time context:ctx];
        [self drawNow:L snapshot:snap context:ctx];
    }
    // The needle's scale, top right of its area; a click toggles it.
    _scaleBadge = NSZeroRect;
    if (L.needle) {
        NSString *mode = L.needleScale == NeedleScale::Fine ? @"FINE" : @"LINEAR";
        _scaleBadge = kathos::ui::drawCornerTag(mode, L.needleRect, color(_colors[ColorText], 0.8),
                                                color(_colors[ColorBackground]), self.toolbarRect, true);
    }
}

// "Now" on the history's right edge: a small triangle at the current value,
// in the in-tune colour while in tune, else the text colour.
- (void)drawNow:(const Layout &)L snapshot:(const Snapshot &)snap context:(CGContextRef)ctx {
    if (!snap.active) return;
    const CGFloat y = historyY(L, snap.cents);
    const CGFloat x = CGRectGetMaxX(L.plot) + 1;
    const CGFloat h = 4 * L.scale;
    CGContextMoveToPoint(ctx, x, y);
    CGContextAddLineToPoint(ctx, x + 1.5 * h, y - h);
    CGContextAddLineToPoint(ctx, x + 1.5 * h, y + h);
    CGContextClosePath(ctx);
    CGContextSetFillColorWithColor(ctx, color(_needleTuned ? _colors[ColorInTune] : _colors[ColorText]).CGColor);
    CGContextFillPath(ctx);
}

#pragma mark - Mouse

- (BOOL)acceptsFirstMouse:(NSEvent *)event { return YES; }

- (void)mouseDown:(NSEvent *)event {
    const NSPoint p = [self convertPoint:event.locationInWindow fromView:nil];
    if (!(event.modifierFlags & NSEventModifierFlagControl) && NSPointInRect(p, NSInsetRect(_scaleBadge, -3, -3)) &&
        self.onToggleScale) {
        self.onToggleScale();
        return;
    }
    [super mouseDown:event];
}

- (bool)inTune:(double)cents {
    return std::fabs(cents) <= _settings.toleranceCents;
}

- (void)drawNeedle:(const Layout &)L snapshot:(const Snapshot &)snap context:(CGContextRef)ctx {
    const CGFloat r = L.radius;
    const uint32_t text = _colors[ColorText];
    // In tune, with hysteresis: in within the tolerance, out a little past it.
    if (!snap.hasNote) {
        _needleTuned = false;
    } else {
        const double edge = _settings.toleranceCents + (_needleTuned ? kInTuneHysteresisCents : 0.0);
        _needleTuned = std::fabs(snap.cents) <= edge;
    }
    const bool tuned = _needleTuned;
    const uint32_t needleColor = tuned ? _colors[ColorInTune] : _colors[ColorOff];
    // A note that stopped stays in place, dimmed.
    const CGFloat alpha = !snap.hasNote ? 0.0 : snap.active ? 1.0 : 0.35;

    // In tune: the 0 zone lights up in the in-tune colour.
    if (tuned && snap.active) {
        const double tol = _settings.toleranceCents;
        addArcBand(ctx, L, -tol, tol, r - 12, r);
        CGContextSetFillColorWithColor(ctx, color(_colors[ColorInTune], kZoneInTuneAlpha).CGColor);
        CGContextFillPath(ctx);
    }

    if (snap.hasNote && _settings.showSettled && snap.hasSettled) {
        // The settled value: a small mark just outside the arc.
        // Its width is an angle, the same on either scale (cents near 0
        // spread wide on the fine one).
        const double at = needleDegrees(snap.settledCents, L.needleScale);
        const CGPoint tip = anglePoint(L, at, r + 1);
        const CGPoint left = anglePoint(L, at - kSettledMarkDegrees, r + 8);
        const CGPoint right = anglePoint(L, at + kSettledMarkDegrees, r + 8);
        CGContextMoveToPoint(ctx, tip.x, tip.y);
        CGContextAddLineToPoint(ctx, left.x, left.y);
        CGContextAddLineToPoint(ctx, right.x, right.y);
        CGContextClosePath(ctx);
        // Off pitch in the off-pitch colour, in tune in the in-tune one.
        const bool settledTuned = [self inTune:snap.settledCents];
        CGContextSetFillColorWithColor(
            ctx, color(settledTuned ? _colors[ColorInTune] : _colors[ColorOff], std::max<CGFloat>(alpha, 0.35)).CGColor);
        CGContextFillPath(ctx);
    }

    // The sticky zone: past +-50 a held note keeps its name up to +-70; the
    // arc extends there, dotted, on the side in use only, at half the
    // scale's angle per cent (TunerScale.h).
    if (snap.hasNote) {
        for (int side : {-1, 1}) {
            const bool live = snap.cents * side > kScaleCents;
            const bool settled = _settings.showSettled && snap.hasSettled && snap.settledCents * side > kScaleCents;
            if (!live && !settled) continue;
            const CGFloat dot[] = {1, 3};
            CGContextSetLineDash(ctx, 0, dot, 2);
            CGContextSetStrokeColorWithColor(ctx, color(text, 0.45).CGColor);
            CGContextSetLineWidth(ctx, 1.0);
            for (int i = 0; i <= 24; ++i) {
                const CGPoint q = arcPoint(L, side * (kScaleCents + (kStickyCents - kScaleCents) * i / 24.0), r);
                if (i == 0) CGContextMoveToPoint(ctx, q.x, q.y);
                else CGContextAddLineToPoint(ctx, q.x, q.y);
            }
            CGContextStrokePath(ctx);
            CGContextSetLineDash(ctx, 0, nullptr, 0);
            for (double c : {60.0, kStickyCents}) {
                const CGPoint a = arcPoint(L, side * c, r);
                const CGPoint b = arcPoint(L, side * c, r - (c == kStickyCents ? 7 : 4));
                CGContextMoveToPoint(ctx, a.x, a.y);
                CGContextAddLineToPoint(ctx, b.x, b.y);
            }
            CGContextStrokePath(ctx);
            const CGPoint lp = arcPoint(L, side * kStickyCents, r + 8 + 7 * L.scale);
            drawText(signedCents(side * static_cast<int>(kStickyCents)),
                     CGRectMake(lp.x - 16 * L.scale, lp.y - 7 * L.scale, 32 * L.scale, 14 * L.scale),
                     monoFont(9 * L.scale), color(text, 0.45));
        }
    }

    const NeedleText t = needleText(r, [self needleLines], L.scale);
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
    const CGFloat noteSize = t.noteSize;
    const CGFloat smallSize = t.smallSize;
    const CGFloat lineH = t.lineH;
    CGFloat y = L.pivot.y - t.top;

    NSColor *noteColor = !snap.hasNote ? color(text, 0.25)
                                       : color(tuned ? _colors[ColorInTune] : text, snap.active ? 1.0 : 0.45);
    const auto accidentals = static_cast<kathos::pitch::Accidentals>(_settings.accidentals);
    const bool settledFirst = _settings.mainReadout == static_cast<int>(MainReadout::Settled) && snap.hasSettled;
    const double mainCents = settledFirst ? snap.settledCents : snap.cents;
    // Line 1: the main value bold and captioned, then the other one; live
    // shows a decimal only while the pitch holds still. Line 2: the main
    // value's frequency and A4's. Line 1 is made first so the neighbours'
    // cents can keep clear of it.
    const CGRect line = CGRectMake(L.pivot.x - r, y + noteSize * 1.2, 2 * r, lineH);
    NSMutableAttributedString *l1 = nil;
    if (snap.hasNote) {
        NSFont *big = monoFont(smallSize * 1.15, NSFontWeightSemibold);
        NSFont *caption = monoFont(smallSize * 0.8);
        NSFont *other = monoFont(smallSize);
        NSColor *muted = color(text, snap.active ? 0.6 : 0.35);
        l1 = [[NSMutableAttributedString alloc]
            initWithString:centsText(mainCents, !settledFirst && snap.steady)
                attributes:@{NSFontAttributeName: big,
                             NSForegroundColorAttributeName: color(tuned ? _colors[ColorInTune] : text,
                                                                   snap.active ? 1.0 : 0.45)}];
        [l1 appendAttributedString:[[NSAttributedString alloc]
                                       initWithString:settledFirst ? @" settled" : @" live"
                                           attributes:@{NSFontAttributeName: caption,
                                                        NSForegroundColorAttributeName: color(text, 0.45)}]];
        NSString *second = !_settings.showSettled ? nil
                           : settledFirst ? [@"live " stringByAppendingString:centsText(snap.cents, snap.steady)]
                           : snap.hasSettled ? [@"settled " stringByAppendingString:centsText(snap.settledCents, false)]
                                             : nil;
        if (second) {
            [l1 appendAttributedString:[[NSAttributedString alloc]
                                           initWithString:[@"    " stringByAppendingString:second]
                                               attributes:@{NSFontAttributeName: other, NSForegroundColorAttributeName: muted}]];
        }
    }
    const CGFloat l1Half = l1 ? l1.size.width / 2 + 6 : 0;

    if (snap.hasNote) {
        NSAttributedString *name = noteText(snap.note, accidentals, noteSize, noteColor);
        NSSize sz = name.size;
        if (sz.width > innerW && sz.width > 0) {
            name = noteText(snap.note, accidentals, noteSize * innerW / sz.width, noteColor);
            sz = name.size;
        }
        [name drawAtPoint:NSMakePoint(L.pivot.x - sz.width / 2, y)];

        // The neighbouring notes either side, on the big note's baseline:
        // dimmed, except the one the reading is nearer to while it is past
        // +-50 under the held name, lit in the off-pitch colour with its own
        // cents under it.
        NSFont *bigFont = [NSFont systemFontOfSize:noteSize weight:NSFontWeightSemibold];
        const CGFloat nSize = std::round(noteSize * kNeighbourSize);
        const Neighbour near = nearerNeighbour(snap.note, mainCents);
        for (int side : {-1, 1}) {
            const bool lit = snap.active && near.lit && near.note == snap.note + side;
            NSFont *f = [NSFont systemFontOfSize:nSize weight:lit ? NSFontWeightSemibold : NSFontWeightRegular];
            NSString *label = plainNoteName(snap.note + side, accidentals);
            // The octave goes: a pitch class beside the note is enough.
            label = [label substringToIndex:label.length - [NSString stringWithFormat:@"%d", kathos::pitch::octaveOf(snap.note + side)].length];
            NSColor *c = lit ? color(_colors[ColorOff]) : color(text, kNeighbourDim);
            NSDictionary *attrs = @{NSFontAttributeName: f, NSForegroundColorAttributeName: c};
            const NSSize ls = [label sizeWithAttributes:attrs];
            const CGFloat cx = L.pivot.x + side * std::max(r * kNeighbourOffset, sz.width / 2 + ls.width / 2 + 8);
            const CGFloat baseline = y + bigFont.ascender;
            [label drawAtPoint:NSMakePoint(cx - ls.width / 2, baseline - f.ascender) withAttributes:attrs];
            if (lit) {
                // Under the name; beside it, outwards, where that would run
                // into line 1.
                NSDictionary *ca = @{NSFontAttributeName: monoFont(smallSize * 0.85, NSFontWeightSemibold),
                                     NSForegroundColorAttributeName: color(_colors[ColorOff])};
                NSString *cents = centsText(near.cents, false);
                const NSSize cs = [cents sizeWithAttributes:ca];
                NSPoint at = NSMakePoint(cx - cs.width / 2, baseline - f.descender + 2);
                if (std::fabs(cx - L.pivot.x) - cs.width / 2 < l1Half) {
                    at = NSMakePoint(side < 0 ? cx - ls.width / 2 - 4 - cs.width : cx + ls.width / 2 + 4,
                                     baseline - f.ascender + (f.ascender - f.descender - cs.height) / 2);
                }
                [cents drawAtPoint:at withAttributes:ca];
            }
        }
    } else {
        drawText(@"\u2013", CGRectMake(L.pivot.x - innerW / 2, y, innerW, noteSize * 1.2),
                 [NSFont systemFontOfSize:noteSize weight:NSFontWeightSemibold], noteColor);
    }
    if (l1) {
        const NSSize ls = l1.size;
        [l1 drawAtPoint:NSMakePoint(L.pivot.x - ls.width / 2, line.origin.y + (lineH - ls.height) / 2)];
    }
    NSString *ref = [NSString stringWithFormat:@"A4 = %g Hz", _settings.referenceHz()];
    NSString *l2 = _settings.showHz && snap.hasNote
                       ? [NSString stringWithFormat:@"%@  \u00B7  %@", hzText(settledFirst ? snap.settledHz : snap.hz), ref]
                       : ref;
    drawText(l2, CGRectOffset(line, 0, lineH), monoFont(smallSize * 0.85), color(text, 0.45));
}

- (void)drawHeader:(const Layout &)L snapshot:(const Snapshot &)snap {
    const uint32_t text = _colors[ColorText];
    const CGRect h = L.headerRect;
    if (!snap.hasNote) {
        drawText(@"–", CGRectMake(h.origin.x, h.origin.y, 40, h.size.height),
                 [NSFont systemFontOfSize:20 * L.scale weight:NSFontWeightSemibold], color(text, 0.25), Align::Left);
        return;
    }
    const bool tuned = [self inTune:snap.cents];
    const CGFloat a = snap.active ? 1.0 : 0.45;
    const CGFloat k = L.scale;
    NSAttributedString *name = noteText(snap.note, static_cast<kathos::pitch::Accidentals>(_settings.accidentals), 22 * k,
                                        color(tuned ? _colors[ColorInTune] : text, a));
    const NSSize sz = name.size;
    [name drawAtPoint:NSMakePoint(h.origin.x + 2, h.origin.y + (h.size.height - sz.height) / 2)];
    CGFloat x = h.origin.x + sz.width + 14 * k;
    drawText(centsText(snap.cents, snap.steady), CGRectMake(x, h.origin.y, 70 * k, h.size.height),
             monoFont(13 * k, NSFontWeightSemibold), color(tuned ? _colors[ColorInTune] : text, a), Align::Left);
    x += 74 * k;
    if (_settings.showHz) {
        drawText(hzText(snap.hz), CGRectMake(x, h.origin.y, 84 * k, h.size.height), monoFont(11 * k),
                 color(text, 0.6 * a), Align::Left);
        x += 88 * k;
    }
    if (_settings.showSettled && snap.hasSettled) {
        drawText([@"settled " stringByAppendingString:centsText(snap.settledCents, false)],
                 CGRectMake(x, h.origin.y, 100 * k, h.size.height), monoFont(11 * k), color(text, 0.8 * a), Align::Left);
    }
}

- (void)drawHistory:(const Layout &)L now:(double)now context:(CGContextRef)ctx {
    const CGRect p = L.plot;
    const double span = L.historySeconds;
    const double oldest = now - span;
    const auto xAt = [&](double t) { return CGRectGetMaxX(p) - static_cast<CGFloat>((now - t) / span) * p.size.width; };
    const uint32_t text = _colors[ColorText];
    const auto &segments = _engine->segments();

    CGContextSaveGState(ctx);
    CGContextClipToRect(ctx, CGRectInset(p, -1, -3));

    // The pitch, a stretch at a time. A stretch is the readings of one note
    // in a row: it ends at a gap, at a note change, at a reading too unclear
    // to trust (TunerEngine::kConfidentClarity), where the pitch leaves its
    // note's window (more than 50 cents off plus the hysteresis that keeps a
    // held note's name; between 50 and that the line is drawn at the edge,
    // or in the widened range while a note settles there: HistoryRange)
    // and at a jump (kMaxStepCents). Then, on dense material:
    // - a stretch shorter than rules.minRun, or of a note with fewer than
    //   rules.minConfident clear readings, is not drawn;
    // - steep parts (glides, attacks) are drawn faint, and (unless
    //   rules.freeGlides) only in a stretch that also holds the note steady
    //   for rules.minRun, so a glide leading into or out of a note shows, a
    //   free-floating one does not;
    // - a glide spanning more than rules.maxGlideCents is left out.
    // The rules loosen with the History detail setting (HistoryRules).
    // Only notes with a line drawn get their label, tick and settled line:
    // on a dense mix a note can pass the gate with readings that jump about
    // and hold no pitch, and a label without a line promises what is not
    // there.
    const double window = kStickyCents;
    const HistoryRules rules = historyRules(static_cast<HistoryDetail>(_settings.historyDetail));
    struct Point {
        CGPoint at;
        double cents;
        bool tuned;
        bool steep;   // the step from the previous point is steep
    };
    std::vector<Point> stretch;
    const auto shownSegment = [&segments, &rules](uint32_t id) {
        for (const Segment &s : segments) {
            if (s.id == id) return s.confident >= rules.minConfident;
        }
        return false;
    };
    uint32_t stretchSegment = 0;
    std::set<uint32_t> drawn;              // notes with a line
    std::vector<std::vector<Point>> kept;  // the stretches to draw
    const auto flush = [&] {
        if (stretch.size() >= static_cast<size_t>(rules.minRun) && shownSegment(stretchSegment)) {
            int held = 0;
            for (const Point &pt : stretch) held += pt.steep ? 0 : 1;
            if (held >= rules.minRun || rules.freeGlides) drawn.insert(stretchSegment);
            kept.push_back(stretch);
        }
        stretch.clear();
    };
    const auto drawStretch = [&](const std::vector<Point> &stretch) {
        {
            int held = 0;
            for (const Point &pt : stretch) held += pt.steep ? 0 : 1;
            const bool glides = held >= rules.minRun || rules.freeGlides;
            // Each glide's whole span, whatever colours it crosses: the
            // steep points in a row, with the point it starts from.
            std::vector<double> glideSpan(stretch.size(), 0.0);
            for (size_t g = 0; g < stretch.size();) {
                if (!stretch[g].steep) {
                    ++g;
                    continue;
                }
                size_t e = g;
                double lo = g > 0 ? stretch[g - 1].cents : stretch[g].cents, hi = lo;
                while (e < stretch.size() && stretch[e].steep) {
                    lo = std::min(lo, stretch[e].cents);
                    hi = std::max(hi, stretch[e].cents);
                    ++e;
                }
                for (size_t k = g; k < e; ++k) glideSpan[k] = hi - lo;
                g = e;
            }
            // Runs of one kind (colour, steepness), each joined to the
            // previous point; a glide's span is checked before it is drawn.
            size_t a = 0;
            bool previousDrawn = false;   // join to the run before only when it was drawn
            while (a < stretch.size()) {
                size_t b = a + 1;
                while (b < stretch.size() && stretch[b].tuned == stretch[a].tuned &&
                       stretch[b].steep == stretch[a].steep) {
                    ++b;
                }
                const bool steep = stretch[a].steep;
                const bool draw = !steep || (glides && glideSpan[a] <= rules.maxGlideCents);
                if (draw) {
                    CGContextBeginPath(ctx);
                    const CGPoint start = a > 0 && previousDrawn ? stretch[a - 1].at : stretch[a].at;
                    CGContextMoveToPoint(ctx, start.x, start.y);
                    CGPoint last = start;
                    for (size_t k = a; k < b; ++k) {
                        const CGPoint q = stretch[k].at;
                        // Thin out points closer than half a pixel.
                        if (k + 1 == b || std::fabs(q.x - last.x) >= 0.5 || std::fabs(q.y - last.y) >= 1.0) {
                            CGContextAddLineToPoint(ctx, q.x, q.y);
                            last = q;
                        }
                    }
                    const uint32_t col = stretch[a].tuned ? _colors[ColorInTune] : _colors[ColorOff];
                    CGContextSetStrokeColorWithColor(ctx, color(col, steep ? kSteepAlpha : 1.0).CGColor);
                    CGContextSetLineWidth(ctx, steep ? kSteepWidth : 1.6);
                    CGContextStrokePath(ctx);
                }
                previousDrawn = draw;
                a = b;
            }
        }
    };
    CGContextSetLineJoin(ctx, kCGLineJoinRound);
    CGContextSetLineCap(ctx, kCGLineCapRound);
    double lastTime = 0;
    double lastCents = 0;
    for (const Reading &r : _engine->history()) {
        if (r.time < oldest) continue;
        if (!r.confident() || std::fabs(r.cents) > window) {
            flush();
            continue;
        }
        const bool joined = !stretch.empty() && r.segment == stretchSegment && r.time - lastTime <= kMaxGapSeconds &&
                            std::fabs(r.cents - lastCents) <= kMaxStepCents;
        if (!joined) flush();
        stretchSegment = r.segment;
        // Steep: the average step over the last kSteepReadings (fewer at a
        // stretch's start).
        bool steep = false;
        if (joined) {
            const size_t back = std::min<size_t>(kSteepReadings, stretch.size());
            const double from = stretch[stretch.size() - back].cents;
            steep = std::fabs(r.cents - from) / static_cast<double>(back) > kSteepStepCents;
        }
        stretch.push_back({CGPointMake(xAt(r.time), historyY(L, r.cents)), r.cents, [self inTune:r.cents], steep});
        lastTime = r.time;
        lastCents = r.cents;
    }
    flush();
    _drawnBeyond = false;
    for (const Segment &s : segments) {
        if (drawn.count(s.id) && s.hasSettled && s.end >= oldest && std::fabs(s.settledCents) > kScaleCents) {
            _drawnBeyond = true;
        }
    }
    // Each drawn note's settled value, dashed, from the end of its attack on:
    // secondary to the trace, but easy to find.
    if (_settings.showSettled) {
        const CGFloat dash[] = {3, 3};
        CGContextSetLineDash(ctx, 0, dash, 2);
        CGContextSetLineWidth(ctx, kSettledLineWidth);
        CGContextSetStrokeColorWithColor(ctx, color(text, kSettledLineAlpha).CGColor);
        for (const Segment &s : segments) {
            if (!drawn.count(s.id) || !s.hasSettled || s.end < oldest) continue;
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

    for (const auto &st : kept) drawStretch(st);
    CGContextRestoreGState(ctx);

    // Note labels, "E2 -3¢", above where each shown note starts, with a tick
    // down to the plot. The most recent note is highlighted; a label that
    // would run into the next one is left out (its tick stays).
    NSFont *font = monoFont(9 * L.scale, NSFontWeightSemibold);
    NSDictionary *attrs = @{NSFontAttributeName: font};
    const auto accidentals = static_cast<kathos::pitch::Accidentals>(_settings.accidentals);
    const Segment *latest = nullptr;
    for (const Segment &s : segments) {
        if (drawn.count(s.id) && s.end >= oldest) latest = &s;
    }
    CGFloat lastRight = -CGFLOAT_MAX;
    for (size_t i = 0; i < segments.size(); ++i) {
        const Segment &s = segments[i];
        if (!drawn.count(s.id) || s.end < oldest) continue;
        const CGFloat startX = xAt(s.start);
        const CGFloat x = std::max(startX, p.origin.x);
        const bool current = &s == latest;
        if (x < lastRight + 6) continue;
        // Room up to where the next shown note starts.
        CGFloat limit = CGRectGetMaxX(p);
        for (size_t j = i + 1; j < segments.size(); ++j) {
            if (drawn.count(segments[j].id)) {
                limit = std::min(limit, xAt(segments[j].start) - 6);
                break;
            }
        }
        const double cents = s.hasSettled ? s.settledCents : s.meanCents;
        NSString *label = [NSString stringWithFormat:@"%@ %@", plainNoteName(s.note, accidentals), centsText(cents, false)];
        const CGFloat w = [label sizeWithAttributes:attrs].width;
        if (x + w > CGRectGetMaxX(p) || x + w > limit + 2) continue;
        // The tick, where the note starts (when that is on screen), under
        // its label only.
        if (startX >= p.origin.x) {
            CGContextSetStrokeColorWithColor(ctx, color(text, current ? 0.55 : 0.25).CGColor);
            CGContextSetLineWidth(ctx, 1.0);
            const CGFloat tx = std::round(startX) + 0.5;
            CGContextMoveToPoint(ctx, tx, L.historyRect.origin.y + L.historyTop - 3);
            CGContextAddLineToPoint(ctx, tx, p.origin.y + kLabelTickLength);
            CGContextStrokePath(ctx);
        }
        const uint32_t col = current && [self inTune:cents] ? _colors[ColorInTune] : text;
        drawText(label, CGRectMake(x + (startX >= p.origin.x ? 3 : 0), L.historyRect.origin.y, w + 1, L.historyTop - 2),
                 font, color(col, current ? 1.0 : 0.55), Align::Left);
        lastRight = x + w;
    }
}

@end
