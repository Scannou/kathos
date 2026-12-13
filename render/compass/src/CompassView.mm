//
//  CompassView.mm
//  kathos-render
//

#import "kathos/render/CompassView.h"

#import "kathos/render/ThemeColor.h"

#include <kathos/pitch/Notes.h>

#include <algorithm>
#include <cmath>

namespace {

using namespace kathos::compass;

constexpr double kPi = 3.14159265358979323846;

NSColor *color(uint32_t argb, CGFloat alpha = 1.0) {
    NSColor *c = kathos::ui::colorFromARGB(argb);
    return alpha < 1.0 ? [c colorWithAlphaComponent:c.alphaComponent * alpha] : c;
}

// Text centred on a point.
void drawCentred(NSString *text, CGPoint at, NSFont *font, NSColor *fg) {
    NSDictionary *attrs = @{NSFontAttributeName: font, NSForegroundColorAttributeName: fg};
    const NSSize sz = [text sizeWithAttributes:attrs];
    [text drawAtPoint:NSMakePoint(at.x - sz.width / 2, at.y - sz.height / 2) withAttributes:attrs];
}

// "F♯" / "G♭".
NSString *pitchClassName(int pc, kathos::pitch::Accidentals accidentals) {
    const kathos::pitch::NoteName n = kathos::pitch::noteName(60 + pc, accidentals);
    NSString *accidental = n.accidental > 0 ? @"♯" : n.accidental < 0 ? @"♭" : @"";
    return [NSString stringWithFormat:@"%c%@", n.letter, accidental];
}

NSString *centsText(double cents) {
    const long c = std::lround(cents);
    if (c == 0) return @"0¢";
    return [NSString stringWithFormat:@"%@%ld¢", c > 0 ? @"+" : @"−", std::labs(c)];
}

// The middle's loudest note and its cents ("avg"), as shares of the inner
// ring's radius: smaller than a chord name, both in the muted text colour,
// so the note does not read as a second tuner beside Kathos Tuner's.
constexpr CGFloat kCentreNoteSize = 0.36;
constexpr CGFloat kCentreCentsSize = 0.3;
// Never smaller than this (points), and this bright (share of the text
// colour), so the cents stay readable in a small panel.
constexpr CGFloat kCentreCentsMinSize = 10.0;
constexpr CGFloat kCentreMutedAlpha = 0.65;

struct Wheel {
    CGPoint centre = CGPointZero;
    CGFloat radius = 0;   // the outer ring
    CGFloat inner = 0;    // where the spokes start
    CGFloat labelSize = 10;
    CGFloat textScale = 1;   // CompassSettings::textSize / 10
    bool valid() const { return radius > 20; }
};

// `roomy`: a larger middle, for chord names.
// `scale`: text size (CompassSettings::textSize) relative to the default.
Wheel wheelFor(CGRect bounds, bool roomy, CGFloat scale) {
    Wheel w;
    w.labelSize = std::clamp<CGFloat>(std::min(bounds.size.width, bounds.size.height) * 0.04, 9, 18) * scale;
    w.textScale = scale;
    const CGFloat margin = w.labelSize * 1.9 + 6;
    w.centre = CGPointMake(CGRectGetMidX(bounds), CGRectGetMidY(bounds));
    w.radius = std::floor(std::min(bounds.size.width, bounds.size.height) / 2 - margin);
    w.inner = std::round(w.radius * (roomy ? 0.26 : 0.2));
    return w;
}

// `degrees` clockwise from straight up, `r` from the centre (y down).
CGPoint polar(const Wheel &w, double degrees, CGFloat r) {
    const double a = degrees * kPi / 180.0;
    return CGPointMake(w.centre.x + r * std::sin(a), w.centre.y - r * std::cos(a));
}

void strokeCircle(CGContextRef ctx, CGPoint c, CGFloat r) {
    CGContextStrokeEllipseInRect(ctx, CGRectMake(c.x - r, c.y - r, 2 * r, 2 * r));
}

} // namespace

@interface KathosCompassLiveView : NSView
@property (nonatomic, copy, nullable) void (^drawHandler)(void);
@end

@implementation KathosCompassLiveView
- (BOOL)isFlipped { return YES; }
- (BOOL)isOpaque { return NO; }
- (NSView *)hitTest:(NSPoint)point { return nil; }
- (void)drawRect:(NSRect)dirtyRect {
    if (self.drawHandler) self.drawHandler();
}
@end

// The view draws the rings and guides, which only change with the settings
// or the size; the live view above it the spokes and the names.
@implementation KathosCompassView {
    CompassSettings _settings;
    const uint32_t *_colors;
    KathosCompassLiveView *_liveView;
}

- (instancetype)initWithFrame:(NSRect)frameRect {
    self = [super initWithFrame:frameRect];
    if (self) {
        self.wantsLayer = YES;
        self.layerContentsRedrawPolicy = NSViewLayerContentsRedrawOnSetNeedsDisplay;
        _liveView = [[KathosCompassLiveView alloc] initWithFrame:self.bounds];
        _liveView.autoresizingMask = NSViewWidthSizable | NSViewHeightSizable;
        _liveView.wantsLayer = YES;
        _liveView.layerContentsRedrawPolicy = NSViewLayerContentsRedrawOnSetNeedsDisplay;
        __weak KathosCompassView *weakSelf = self;
        _liveView.drawHandler = ^{ [weakSelf drawLive]; };
        [self addSubview:_liveView];
        [self reloadDisplay];
    }
    return self;
}

- (BOOL)isFlipped { return YES; }
- (BOOL)isOpaque { return NO; }

- (void)applySettings:(const CompassSettings &)settings {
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

#pragma mark - Still parts

- (void)drawRect:(NSRect)dirtyRect {
    CGContextRef ctx = [[NSGraphicsContext currentContext] CGContext];
    [color(_colors[ColorBackground]) setFill];
    NSRectFill(self.bounds);
    const Wheel w = wheelFor(self.bounds, _settings.centre == static_cast<int>(Centre::Chord), _settings.textSize / 10.0);
    if (!w.valid()) return;
    const uint32_t text = _colors[ColorText];

    CGContextSetLineWidth(ctx, 1.0);
    // A faint guide down the middle of each slot: an untilted spoke lies on it.
    CGContextSetStrokeColorWithColor(ctx, color(text, 0.08).CGColor);
    for (int slot = 0; slot < kNotes; ++slot) {
        const CGPoint a = polar(w, slot * 30.0, w.inner);
        const CGPoint b = polar(w, slot * 30.0, w.radius);
        CGContextMoveToPoint(ctx, a.x, a.y);
        CGContextAddLineToPoint(ctx, b.x, b.y);
    }
    CGContextStrokePath(ctx);

    // The rings, the slots' edges and their middles.
    CGContextSetStrokeColorWithColor(ctx, color(text, 0.3).CGColor);
    strokeCircle(ctx, w.centre, w.radius);
    CGContextSetStrokeColorWithColor(ctx, color(text, 0.15).CGColor);
    strokeCircle(ctx, w.centre, w.inner);
    CGContextSetStrokeColorWithColor(ctx, color(text, 0.3).CGColor);
    for (int slot = 0; slot < kNotes; ++slot) {
        const CGPoint e0 = polar(w, slot * 30.0 + 15.0, w.radius - 5);
        const CGPoint e1 = polar(w, slot * 30.0 + 15.0, w.radius);
        CGContextMoveToPoint(ctx, e0.x, e0.y);
        CGContextAddLineToPoint(ctx, e1.x, e1.y);
        const CGPoint m0 = polar(w, slot * 30.0, w.radius);
        const CGPoint m1 = polar(w, slot * 30.0, w.radius + 4);
        CGContextMoveToPoint(ctx, m0.x, m0.y);
        CGContextAddLineToPoint(ctx, m1.x, m1.y);
    }
    CGContextStrokePath(ctx);
}

#pragma mark - Live parts

- (void)drawLive {
    if (!_engine) return;
    const Wheel w = wheelFor(self.bounds, _settings.centre == static_cast<int>(Centre::Chord), _settings.textSize / 10.0);
    if (!w.valid()) return;
    CGContextRef ctx = [[NSGraphicsContext currentContext] CGContext];
    const Chroma &c = _engine->chroma();
    const auto order = static_cast<Order>(_settings.order);
    const auto accidentals = static_cast<kathos::pitch::Accidentals>(_settings.accidentals);
    const uint32_t text = _colors[ColorText];

    double length[kNotes];
    int loudest = -1;
    for (int pc = 0; pc < kNotes; ++pc) {
        length[pc] = spokeLength(c.power[pc], c.top, _settings.rangeDb, _settings.gateDb);
        if (length[pc] > 0 && (loudest < 0 || c.power[pc] > c.power[loudest])) loudest = pc;
    }
    const CGFloat span = w.radius - w.inner;
    const auto tip = [&](int pc) {
        return polar(w, spokeAngle(pc, c.cents[pc], order, _settings.leanCents),
                     w.inner + static_cast<CGFloat>(length[pc]) * span);
    };

    // The shape through the tips, in wheel order.
    if (_settings.outline && loudest >= 0) {
        int bySlot[kNotes];
        for (int pc = 0; pc < kNotes; ++pc) bySlot[slotOf(pc, order)] = pc;
        for (int slot = 0; slot < kNotes; ++slot) {
            const CGPoint p = tip(bySlot[slot]);
            if (slot == 0) CGContextMoveToPoint(ctx, p.x, p.y);
            else CGContextAddLineToPoint(ctx, p.x, p.y);
        }
        CGContextClosePath(ctx);
        CGContextSetFillColorWithColor(ctx, color(_colors[ColorNotes], 0.14).CGColor);
        CGContextSetStrokeColorWithColor(ctx, color(_colors[ColorNotes], 0.5).CGColor);
        CGContextSetLineWidth(ctx, 1.0);
        CGContextSetLineJoin(ctx, kCGLineJoinRound);
        CGContextDrawPath(ctx, kCGPathFillStroke);
    }

    // The spokes, quietest first so the loud ones lie on top.
    int byLevel[kNotes];
    for (int pc = 0; pc < kNotes; ++pc) byLevel[pc] = pc;
    std::sort(byLevel, byLevel + kNotes, [&](int a, int b) { return length[a] < length[b]; });
    const CGFloat width = std::max<CGFloat>(2.0, w.radius * 0.035);
    CGContextSetLineCap(ctx, kCGLineCapRound);
    for (int pc : byLevel) {
        if (length[pc] <= 0.002) continue;
        const CGFloat l = static_cast<CGFloat>(length[pc]);
        const CGPoint from = polar(w, spokeAngle(pc, c.cents[pc], order, _settings.leanCents), w.inner);
        const CGPoint to = tip(pc);
        const uint32_t col = pc == loudest ? _colors[ColorLoudest] : _colors[ColorNotes];
        CGContextSetStrokeColorWithColor(ctx, color(col, 0.3 + 0.7 * l).CGColor);
        CGContextSetLineWidth(ctx, width * (0.55 + 0.45 * l));
        CGContextMoveToPoint(ctx, from.x, from.y);
        CGContextAddLineToPoint(ctx, to.x, to.y);
        CGContextStrokePath(ctx);
    }

    // The chord, when the middle shows it and there is one.
    const auto centre = static_cast<Centre>(_settings.centre);
    const Chord chord = centre == Centre::Chord ? _engine->chord() : Chord{};
    bool inChord[kNotes] = {};
    {
        int notes[5];
        const int n = chordNotes(chord, notes);
        for (int i = 0; i < n; ++i) inChord[notes[i]] = true;
    }

    // The names round the outside, brighter as their note is louder; a
    // chord's notes in full.
    NSFont *font = [NSFont systemFontOfSize:w.labelSize weight:NSFontWeightSemibold];
    for (int pc = 0; pc < kNotes; ++pc) {
        const CGPoint at = polar(w, slotOf(pc, order) * 30.0, w.radius + 6 + w.labelSize * 0.9);
        const uint32_t col = pc == loudest ? _colors[ColorLoudest] : inChord[pc] ? _colors[ColorNotes] : text;
        const CGFloat alpha = inChord[pc] ? 1.0 : 0.35 + 0.65 * static_cast<CGFloat>(length[pc]);
        drawCentred(pitchClassName(pc, accidentals), at, font, color(col, alpha));
    }

    if (centre == Centre::Nothing || w.inner < 22) return;
    if (chord.valid()) {
        // The name, as large as fits across the middle.
        NSString *name = @(chordName(chord, [&](int pc) {
                               return std::string(pitchClassName(pc, accidentals).UTF8String);
                           }).c_str());
        const CGFloat room = w.inner * 1.7;
        CGFloat size = std::round(w.inner * 0.55);
        NSFont *big = [NSFont systemFontOfSize:size weight:NSFontWeightSemibold];
        const CGFloat width = [name sizeWithAttributes:@{NSFontAttributeName: big}].width;
        if (width > room) {
            size = std::max<CGFloat>(7, std::floor(size * room / width));
            big = [NSFont systemFontOfSize:size weight:NSFontWeightSemibold];
        }
        drawCentred(name, w.centre, big, color(_colors[ColorLoudest]));
        return;
    }
    // The loudest note and its cents, small and muted alike: the cents are
    // the loudness-weighted average of every peak with that name in every
    // octave, not one note's tuning (Kathos Tuner measures that), so they
    // are labelled "avg" and kept quiet. Quieter still when standing in for
    // a chord.
    if (loudest >= 0) {
        NSFont *big = [NSFont systemFontOfSize:std::round(w.inner * kCentreNoteSize * w.textScale) weight:NSFontWeightRegular];
        NSFont *small = [NSFont monospacedDigitSystemFontOfSize:std::max(kCentreCentsMinSize * w.textScale, std::round(w.inner * kCentreCentsSize * w.textScale))
                                                          weight:NSFontWeightRegular];
        // Within the hub: a large text size in a small wheel shrinks to fit.
        NSString *cents = [centsText(c.cents[loudest]) stringByAppendingString:@" avg"];
        const CGFloat room = w.inner * 1.7;
        const CGFloat width = [cents sizeWithAttributes:@{NSFontAttributeName: small}].width;
        if (width > room) {
            small = [NSFont monospacedDigitSystemFontOfSize:std::max<CGFloat>(6, std::floor(small.pointSize * room / width))
                                                      weight:NSFontWeightRegular];
        }
        const CGFloat a = centre == Centre::Chord ? 0.5 : 0.75;
        drawCentred(pitchClassName(loudest, accidentals), CGPointMake(w.centre.x, w.centre.y - w.inner * 0.14), big,
                    color(text, kCentreMutedAlpha * a));
        drawCentred(cents, CGPointMake(w.centre.x, w.centre.y + w.inner * 0.38), small, color(text, kCentreMutedAlpha * a));
    }
}

@end
