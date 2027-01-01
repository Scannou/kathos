//
//  TunerPicture.cpp
//  kathos-render
//

#include "kathos/render/TunerPicture.h"

#include "kathos/render/CornerTag.h"
#include "kathos/render/TextBox.h"

#include <kathos/pitch/Notes.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <limits>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace kathos::tuner {

namespace {

using ui::Align;
using ui::Canvas;
using ui::Colour;
using ui::Font;
using ui::numberText;
using ui::Point;
using ui::Rect;
using ui::Size;
using ui::TextRun;
using ui::Weight;

constexpr double kPi = 3.14159265358979323846;
// Room above the arc for its labels.
constexpr double kArcLabelRoom = 22.0;
// The needle covers the outer part of the radius, from this share out past
// the arc; the note's name sits below it (its top at kNoteTop of the
// radius), so the two never meet. The readouts may run on below the pivot,
// which draws nothing.
constexpr double kNeedleInner = 0.5;
constexpr double kNoteTop = 0.46;

// In tune: within the tolerance to enter, and this much more to leave, so
// the colour does not flicker at the edge.
constexpr double kInTuneHysteresisCents = 1.0;
// The 0 zone on the arc, drawn brighter while in tune, but a little
// see-through still, so the needle (the same colour) shows over it.
constexpr double kZoneAlpha = 0.28;
constexpr double kZoneInTuneAlpha = 0.5;
// The arc runs from -50 cents to +50 over +-kArcDegrees (TunerScale.h).
// The furthest the needle goes (the sticky zone's end): its room beside the
// arc is kept always, so the arc does not resize when the zone appears.
const double kMaxAngle = maxNeedleDegrees() * kPi / 180.0;
// Half the settled mark's width, degrees (2.2 cents on the linear scale).
constexpr double kSettledMarkDegrees = 2.2 * kArcDegrees / kScaleCents;
// Neighbouring notes beside the big one: their size relative to it, how far
// out their middles sit (share of the radius: far enough that the needle in
// the sticky zone passes above them), and the dimmed text level.
constexpr double kNeighbourSize = 0.3;
constexpr double kNeighbourOffset = 0.68;
constexpr double kNeighbourDim = 0.35;
constexpr double kRange = 50.0;   // cents either side

// Below this height (history above or below) or width (history beside it)
// the combined view shows the needle alone.
constexpr double kMinCombinedHeight = 220.0;
constexpr double kMinCombinedWidth = 380.0;
// Lined up with a Spectrogram's time axis (Kathos Suite): the least the
// history's plot and the needle beside it may take, else it stays as set.
constexpr double kMinLinkedPlotWidth = 80.0;
constexpr double kMinLinkedNeedleWidth = 200.0;
// The most a lined-up history can show: what the engine keeps.
constexpr double kMaxLinkedSeconds = 30.0;
// The needle's share of the combined view, stacked and side by side.
constexpr double kNeedleShareStacked = 0.56;
constexpr double kNeedleShareBeside = 0.46;
constexpr double kCombinedGap = 6.0;
// History-only view: the current note's strip along the top.
constexpr double kHeaderHeight = 30.0;
// History: room for the cents labels on the left, note labels on top.
constexpr double kHistoryLeft = 30.0;
constexpr double kEveryNoteLeft = 38.0;   // with a second column of names
constexpr double kHistoryTop = 16.0;
// A gap in the readings longer than this breaks the line.
constexpr double kMaxGapSeconds = 0.035;
// The settled-value lines in the history: secondary to the trace, but
// clearly there.
constexpr double kSettledLineWidth = 1.3;
constexpr double kSettledLineAlpha = 0.8;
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
constexpr size_t kSteepReadings = 3;
constexpr double kSteepAlpha = 0.3;
constexpr double kSteepWidth = 1.0;
// How short a stretch, how few clear readings a note and how wide a glide
// the history still draws: HistoryRules, per the History detail setting.
// How far a note label's tick reaches into the plot.
constexpr double kLabelTickLength = 4.0;

// --- Text ---

// Digits of one width, so that readouts do not jitter.
Font monoFont(double size, Weight weight = Weight::Regular) { return {size, weight, true}; }

// "+3.2¢"; a minus sign rather than a hyphen.
std::string centsText(double cents, bool decimals = true) {
    const double shown = decimals ? std::round(cents * 10.0) / 10.0 : std::round(cents);
    if (shown == 0.0) return decimals ? "0.0¢" : "0¢";
    return (shown > 0 ? "+" : "−") + numberText(std::fabs(shown), decimals ? 1 : 0) + "¢";
}

// "+25"
std::string signedCents(int c) { return (c > 0 ? "+" : "") + numberText(c, 0); }

std::string hzText(double hz) { return numberText(hz, hz >= 1000.0 ? 1 : 2) + " Hz"; }

// The note's letter large, the accidental raised and the octave lowered.
std::vector<TextRun> noteText(int note, pitch::Accidentals accidentals, double size, Colour colour) {
    const pitch::NoteName n = pitch::noteName(note, accidentals);
    const Font big{size, Weight::Semibold}, small{size * 0.45, Weight::Semibold};
    std::vector<TextRun> runs{{std::string(1, n.letter), big, colour}};
    if (n.accidental != 0) runs.push_back({n.accidental > 0 ? "♯" : "♭", small, colour, size * 0.38});
    runs.push_back({std::to_string(n.octave), small, colour});
    return runs;
}

// The note and its readouts inside the arc: sizes, and where the block
// starts and ends, measured up from the pivot.
struct NeedleText {
    double noteSize = 0, smallSize = 0, lineH = 0;
    double top = 0;      // pivot.y minus this is the block's top
    double bottom = 0;   // and its bottom
};

// Under the note: the values (main, then the other), then the frequency and
// A4's.
constexpr int kNeedleLines = 2;

NeedleText needleText(double r, double scale) {
    NeedleText t;
    t.noteSize = std::clamp(r * 0.32, 12.0, 96.0);
    t.smallSize = std::clamp(r * 0.075, 9.0, 15.0) * scale;
    t.lineH = t.smallSize * 1.45;
    t.top = r * kNoteTop;
    t.bottom = t.top - (t.noteSize * 1.2 + kNeedleLines * t.lineH);
    return t;
}

} // namespace

// --- Layout ---

struct TunerLayout {
    bool needle = false;
    bool history = false;
    bool header = false;   // history alone: the current note on top
    Rect needleRect;
    Rect historyRect;
    Rect plot;   // the history's cents-against-time area
    Rect headerRect;
    Point pivot;
    double radius = 0;
    // Text size (TunerSettings::textSize) relative to the default, and the
    // room the history's labels take with it.
    double scale = 1;
    double historyLeft = kHistoryLeft;
    double historyTop = kHistoryTop;
    double headerHeight = kHeaderHeight;
    NeedleScale needleScale = NeedleScale::Linear;
    double historyRange = kRange;   // cents either side: +-50, +-75 while extended, between them for a moment
    double historySeconds = 10;     // across the plot
    bool bassLine = false;          // the history has notes up its side, not cents:
    double lowestNote = kBassLowestNote, highestNote = kBassHighestNote;   // these, ...
    int noteRows = 1;               // ... this many once they stand still
    bool everyNote = false;         // ... each with its name
    double delay = 0;               // linked: seconds the sound at the plot's right edge lies behind
    bool linked = false;            // plot and speed follow a Spectrogram's (labels right of the plot)

    // A point `degrees` from straight up, `r` from the pivot.
    Point anglePoint(double degrees, double r) const {
        const double a = degrees * kPi / 180.0;
        return {pivot.x + r * std::sin(a), pivot.y - r * std::cos(a)};
    }
    // A point on the needle's arc: `cents` along it, through needleDegrees:
    // the linear or fine scale, and the sticky zone.
    Point arcPoint(double cents, double r) const { return anglePoint(needleDegrees(cents, needleScale), r); }

    double historyY(double cents) const {
        const double c = std::clamp(cents, -historyRange, historyRange);
        return plot.midY() - c / historyRange * plot.h / 2;
    }
    // With notes up the side: the middle of a note's row (MIDI number), or
    // between them.
    double noteRowHeight() const { return plot.h / (highestNote - lowestNote + 1); }
    double noteY(double note) const { return plot.maxY() - (note - lowestNote + 0.5) * noteRowHeight(); }

private:
    friend class TunerPicture;
    void split(const Rect& b, View view, HistorySide side, Size size);
    void link(const Rect& b, HistorySide side, Size size, const ui::TimeAxis& axis);
    void placeNeedle();
    void placePlot();
};

// The areas of the needle and the history within `b`.
void TunerLayout::split(const Rect& b, View view, HistorySide side, Size size) {
    needle = view != View::History;
    history = view != View::Needle;
    const bool beside = side == HistorySide::Left || side == HistorySide::Right;
    if (view == View::NeedleAndHistory && (beside ? size.w < kMinCombinedWidth : size.h < kMinCombinedHeight)) {
        history = false;
    }
    if (needle && history) {
        if (beside) {
            const double needleW = std::round(b.w * kNeedleShareBeside);
            const double historyW = b.w - needleW - kCombinedGap;
            const bool historyFirst = side == HistorySide::Left;
            needleRect = {historyFirst ? b.x + historyW + kCombinedGap : b.x, b.y, needleW, b.h};
            historyRect = {historyFirst ? b.x : b.x + needleW + kCombinedGap, b.y, historyW, b.h};
        } else {
            const double needleH = std::round(b.h * kNeedleShareStacked);
            const double historyH = b.h - needleH - kCombinedGap;
            const bool historyFirst = side == HistorySide::Above;
            needleRect = {b.x, historyFirst ? b.y + historyH + kCombinedGap : b.y, b.w, needleH};
            historyRect = {b.x, historyFirst ? b.y : b.y + needleH + kCombinedGap, b.w, historyH};
        }
    } else if (needle) {
        needleRect = b;
    } else {
        header = true;
        headerRect = {b.x, b.y, b.w, headerHeight};
        historyRect = {b.x, b.y + headerHeight + 4, b.w, b.h - headerHeight - 4};
    }
}

// Lined up with a Spectrogram above or below: the plot takes its edges,
// the cents labels go right of it, and beside the needle the needle takes
// what is left on its side. Only where that all fits.
void TunerLayout::link(const Rect& b, HistorySide side, Size size, const ui::TimeAxis& axis) {
    const double labels = historyLeft;
    // The picture's own edges, not the inset ones: the Spectrogram's plot
    // runs right to its panel's edge.
    const double x0 = std::max(axis.left, 0.0);
    const double x1 = std::min(axis.right, size.w - labels);
    if (x1 - x0 < kMinLinkedPlotWidth || std::fabs(x0 - axis.left) >= 1 || std::fabs(x1 - axis.right) >= 1) return;
    // The second column of names takes the room there is beside the plot.
    if (everyNote) historyLeft = std::max(labels, std::min(size.w - x1, std::round(kEveryNoteLeft * scale)));
    const Rect plotAndLabels{x0, historyRect.y, x1 + historyLeft - x0, historyRect.h};
    const bool beside = side == HistorySide::Left || side == HistorySide::Right;
    if (needle && beside) {
        const double left = side == HistorySide::Left ? plotAndLabels.maxX() + kCombinedGap : b.x;
        const double right = side == HistorySide::Left ? b.maxX() : x0 - kCombinedGap;
        if (right - left < kMinLinkedNeedleWidth) return;
        needleRect = {left, b.y, right - left, b.h};
    }
    linked = true;
    historyRect = plotAndLabels;
    if (header) headerRect = {historyRect.x, headerRect.y, historyRect.w, headerRect.h};
    historySeconds = std::min(kMaxLinkedSeconds, (x1 - x0) / axis.pointsPerSecond);
    delay = axis.delay;
}

void TunerLayout::placeNeedle() {
    const Rect r = needleRect;
    // What the gauge draws: from the labels above the arc down to the
    // lowest of the arc's ends, the needle's inner end and the last
    // readout. The pivot itself draws nothing, so the room under the
    // text is not kept: in a short area the arc grows into it, and the
    // pivot may lie below the area's edge.
    const auto below = [&](double rad) { return std::min(rad * std::cos(kMaxAngle), needleText(rad, scale).bottom); };
    const double labelRoom = kArcLabelRoom * scale;
    const auto drawnHeight = [&](double rad) { return rad + labelRoom - below(rad); };
    // As large as the width allows (room beside the arc for its labels),
    // then as large as fits the height.
    const double byWidth = (r.w / 2 - 24 * scale) / std::sin(kMaxAngle);
    double lo = 10, hi = std::max(10.0, byWidth);
    if (drawnHeight(hi) > r.h) {
        for (int i = 0; i < 24; ++i) {
            const double mid = (lo + hi) / 2;
            (drawnHeight(mid) <= r.h ? lo : hi) = mid;
        }
        hi = lo;
    }
    radius = std::floor(hi);
    // Centred in its area.
    const double above = radius + labelRoom;
    const double pivotY = std::round(r.midY() + (above + below(radius)) / 2);
    pivot = {r.midX(), std::max(pivotY, r.y + above)};
}

void TunerLayout::placePlot() {
    const Rect h = historyRect;
    plot = {linked ? h.x : h.x + historyLeft, h.y + historyTop, h.w - historyLeft - (linked ? 0 : 4), h.h - historyTop - 2};
    if (plot.w < 20 || plot.h < 20) history = false;
}

TunerLayout TunerPicture::layout(const Frame& frame) const {
    const TunerSettings& s = frame.settings;
    const auto side = static_cast<HistorySide>(s.historySide);
    TunerLayout L;
    L.scale = s.textSize / 10.0;
    L.needleScale = static_cast<NeedleScale>(s.needleScale);
    L.historyRange = historyRangeCents(static_cast<HistoryScale>(s.historyScale), _historyRange);
    L.historySeconds = s.historySeconds;
    L.bassLine = s.showsBassLine();
    L.everyNote = L.bassLine && s.everyNote;
    L.lowestNote = _noteRange.low();
    L.highestNote = _noteRange.high();
    L.noteRows = _noteRange.rows();
    L.historyLeft = std::round(kHistoryLeft * L.scale);
    L.historyTop = std::round(kHistoryTop * L.scale);
    L.headerHeight = std::round(kHeaderHeight * L.scale);
    const Rect b = Rect{0, 0, frame.size.w, frame.size.h}.inset(8, 6);
    if (b.w < 40 || b.h < 40) return L;
    L.split(b, static_cast<View>(s.view), side, frame.size);
    if (L.history && frame.axis && frame.axis->pointsPerSecond > 0) L.link(b, side, frame.size, *frame.axis);
    if (L.everyNote && !L.linked) L.historyLeft = std::round(kEveryNoteLeft * L.scale);
    if (L.needle) L.placeNeedle();
    if (L.history) L.placePlot();
    return L;
}

double TunerPicture::historySeconds(const Frame& frame) const { return layout(frame).historySeconds; }

bool TunerPicture::update(const TunerSettings& settings, const TunerEngine& engine) {
    // Wider while a note drawn in the history settles beyond +-50. Only drawn
    // ones: on dense material a note can be labelled by the engine yet hold no
    // line, and widening for it shows nothing.
    const bool changed = _historyRange.update(_drawnBeyond, engine.time());
    if (settings.showsBassLine()) return _noteRange.update(_lowestDrawn, _highestDrawn, engine.time());
    return changed && static_cast<HistoryScale>(settings.historyScale) == HistoryScale::Auto;
}

// --- Still parts ---

namespace {

void line(Canvas& canvas, Point from, Point to, const ui::Stroke& stroke) {
    canvas.moveTo(from);
    canvas.lineTo(to);
    canvas.stroke(stroke);
}

// The band between radii r0 and r1 from `from` to `to` cents.
void fillArcBand(Canvas& canvas, const TunerLayout& L, double from, double to, double r0, double r1, Colour colour) {
    constexpr int kSteps = 32;
    const auto cents = [&](int i) { return from + (to - from) * i / kSteps; };
    canvas.moveTo(L.arcPoint(cents(0), r1));
    for (int i = 1; i <= kSteps; ++i) canvas.lineTo(L.arcPoint(cents(i), r1));
    for (int i = kSteps; i >= 0; --i) canvas.lineTo(L.arcPoint(cents(i), r0));
    canvas.closePath();
    canvas.fill(colour);
}

// The box of a label on the arc.
Rect arcLabelBox(const TunerLayout& L, double cents) {
    const Point p = L.arcPoint(cents, L.radius + 8 + 7 * L.scale);
    return {p.x - 16 * L.scale, p.y - 7 * L.scale, 32 * L.scale, 14 * L.scale};
}

void drawScale(Canvas& canvas, const TunerPicture::Frame& frame, const TunerLayout& L) {
    const double r = L.radius;
    const uint32_t text = frame.colours[ColorText];

    // The in-tune zone.
    const double tol = frame.settings.toleranceCents;
    fillArcBand(canvas, L, -tol, tol, r - 12, r, {frame.colours[ColorInTune], kZoneAlpha});

    // The arc and its ticks. Linear: every 5 cents, longer at 0 and every 25.
    // Fine: every cent within +-10, every 5 beyond, longer at 0, 10 and 25.
    const bool fine = L.needleScale == NeedleScale::Fine;
    const auto labelled = [fine](int c) { return c == 0 || std::abs(c) == 25 || std::abs(c) == 50 || (fine && std::abs(c) == 10); };
    for (int c = -50; c <= 50; ++c) {
        if (c % 5 != 0 && !(fine && std::abs(c) <= 10)) continue;
        const bool major = labelled(c);
        const double length = c == 0 ? 16 : major ? 11 : (c % 5 == 0 ? (c % 10 == 0 ? 7 : 5) : 4);
        line(canvas, L.arcPoint(c, r), L.arcPoint(c, r - length), {{text, major ? 0.75 : 0.4}, c == 0 ? 2.0 : major ? 1.5 : 1.0});
    }
    canvas.moveTo(L.arcPoint(-kRange, r));
    for (int i = 1; i <= 128; ++i) canvas.lineTo(L.arcPoint(-kRange + 2 * kRange * i / 128, r));
    canvas.stroke({{text, 0.3}});

    // Labels outside the settled mark (which sits just outside the arc).
    for (int c : {-50, -25, -10, 0, 10, 25, 50}) {
        if (labelled(c)) drawInBox(canvas, signedCents(c), arcLabelBox(L, c), monoFont(9 * L.scale), {text, 0.6});
    }
}

// The labels' column beside the history's plot.
struct LabelColumn {
    double x, w;
    Align align;
};

LabelColumn labelColumn(const TunerLayout& L) {
    const double gap = L.everyNote ? 6 : 9;
    if (L.linked) return {L.plot.maxX() + gap, L.historyLeft - gap, Align::Left};
    return {L.historyRect.x, L.historyLeft - 5, Align::Right};
}

// How much time the history shows, in the corner above its labels.
void drawSpan(Canvas& canvas, const TunerPicture::Frame& frame, const TunerLayout& L) {
    const LabelColumn labels = labelColumn(L);
    const double seconds = L.historySeconds;
    const bool whole = std::fabs(seconds - std::round(seconds)) < 0.05;
    drawInBox(canvas, numberText(seconds, whole ? 0 : 1) + " s", {labels.x, L.historyRect.y, labels.w, L.historyTop - 2},
              monoFont(8.5 * L.scale), {frame.colours[ColorText], 0.4}, labels.align);
}

// The notes named beside their rows: every one, the white keys, or a few
// evenly spread, as there is room; always the Cs.
bool namesNote(int note, double rowHeight, double lineHeight) {
    struct Choice {
        double apart;   // the fewest rows between two of them
        std::vector<int> names;
    };
    static const std::vector<Choice> choices = {
        {0.85, {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11}}, {1.4, {0, 2, 4, 5, 7, 9, 11}}, {3, {0, 4, 9}}, {5, {0, 7}}, {12, {0}}};
    const int name = pitch::pitchClass(note);
    for (const Choice& c : choices) {
        if (c.apart * rowHeight < lineHeight && c.apart < 12) continue;
        return std::find(c.names.begin(), c.names.end(), name) != c.names.end();
    }
    return false;
}

// With every note named in two columns: the smallest names, and how tall a row
// has to be for them, in font sizes.
constexpr double kSmallestNoteName = 6.5;
constexpr double kNoteNameRow = 0.9;

// The bass line's grid: a row for each note, the black keys' tinted, as in a
// piano roll. A note in tune runs along the middle of its row.
void drawNoteGrid(Canvas& canvas, const TunerPicture::Frame& frame, const TunerLayout& L) {
    const Rect p = L.plot;
    const uint32_t text = frame.colours[ColorText];
    const double row = L.noteRowHeight(), lh = 11 * L.scale;
    const LabelColumn labels = labelColumn(L);
    const auto names = static_cast<pitch::Accidentals>(frame.settings.accidentals);
    // As many names as there will be room for once the range stands still.
    const double restingRow = p.h / L.noteRows;
    // Every note's: in one column where the rows are tall enough, otherwise
    // the black keys' in a second one, farther from the plot. E and F, B and C
    // stay one row apart, so in low rows the names are smaller too.
    const double fontSize = 8.5 * L.scale, smallest = std::min(fontSize, kSmallestNoteName);
    const bool twoColumns = L.everyNote && !namesNote(1, restingRow, lh) && restingRow >= smallest * kNoteNameRow;
    const Font font = monoFont(twoColumns ? std::clamp(restingRow / kNoteNameRow, smallest, fontSize) : fontSize);
    const double inner = twoColumns ? Canvas::textSize("C3", font).w + 2.0 * L.scale : 0.0;
    const int lowest = static_cast<int>(std::floor(L.lowestNote)), highest = static_cast<int>(std::ceil(L.highestNote));
    for (int note = lowest; note <= highest; ++note) {
        const double y = L.noteY(note);
        // A row that is only coming in or going is cut off at the plot's edge.
        const double top = std::max(p.y, y - row / 2), bottom = std::min(p.maxY(), y + row / 2);
        const bool black = pitch::noteName(note).accidental != 0;
        if (bottom > top && black) canvas.fillRect({p.x, top, p.w, bottom - top}, {text, 0.045});
        if (y < p.y || y > p.maxY()) continue;
        if (twoColumns && black) {
            const double x = L.linked ? labels.x + inner : labels.x;
            drawInBox(canvas, pitch::noteSymbolText(note, names), {x, y - lh / 2, labels.w - inner, lh}, font, {text, 0.4}, labels.align);
            continue;
        }
        if (!twoColumns && !namesNote(note, restingRow, lh)) continue;
        const bool c = pitch::pitchClass(note) == 0;
        const double lineY = std::round(y) + 0.5;
        line(canvas, {p.x, lineY}, {p.maxX(), lineY}, {{text, c ? 0.28 : 0.12}});
        drawInBox(canvas, pitch::noteSymbolText(note, names), {labels.x, y - lh / 2, labels.w, lh}, font, {text, c ? 0.75 : 0.5},
                  labels.align);
    }
}

void drawGrid(Canvas& canvas, const TunerPicture::Frame& frame, const TunerLayout& L) {
    const Rect p = L.plot;
    const uint32_t text = frame.colours[ColorText];
    // Across the plot between two values, the upper one first.
    const auto band = [&](double from, double to, Colour colour) {
        canvas.fillRect({p.x, L.historyY(from), p.w, L.historyY(to) - L.historyY(from)}, colour);
    };

    const double tol = frame.settings.toleranceCents;
    band(tol, -tol, {frame.colours[ColorInTune], 0.16});

    // Extended (a note settled beyond +-50): +-75, the room past +-50 tinted
    // and +-50 dotted.
    const bool extended = L.historyRange > kRange;
    if (extended) {
        band(L.historyRange, kRange, {text, 0.035});
        band(-kRange, -L.historyRange, {text, 0.035});
    }
    const Font font = monoFont(8.5 * L.scale);
    const auto [labelX, labelW, align] = labelColumn(L);

    const int edge = static_cast<int>(extended ? kExtendedRangeCents : kRange);
    std::vector<int> lines = {-50, -25, 0, 25, 50};
    if (extended) lines = {-edge, -50, -25, 0, 25, 50, edge};
    for (int c : lines) {
        // +-75 come in once the range has all but got there.
        if (std::abs(c) > L.historyRange + 1) continue;
        const double y = std::round(L.historyY(c)) + 0.5;
        const bool inner = std::abs(c) == 50 && extended;
        ui::Stroke stroke{{text, c == 0 ? 0.35 : inner ? 0.3 : 0.14}};
        if (std::abs(c) == 25) stroke.dash = stroke.gap = 3;
        if (inner) {
            stroke.dash = 1;
            stroke.gap = 3;
        }
        line(canvas, {p.x, y}, {p.maxX(), y}, stroke);
        // The edge labels sit inside the plot (below the top, above the
        // bottom), clear of the time span in the corner above.
        const double lh = 14 * L.scale;
        // In a short plot +-50 would crowd the +-75 labels: left out.
        if (inner && std::fabs(L.historyY(-L.historyRange) - L.historyY(-kRange)) < lh * 1.4) continue;
        const double labelY = c == edge ? y : c == -edge ? y - lh : y - lh / 2;
        drawInBox(canvas, signedCents(c), {labelX, labelY, labelW, lh}, font, {text, 0.5}, align);
    }
}

} // namespace

void TunerPicture::drawStill(Canvas& canvas, const Frame& frame) const {
    canvas.clear({0, 0, frame.size.w, frame.size.h}, {frame.colours[ColorBackground]});
    const TunerLayout L = layout(frame);
    if (L.needle) drawScale(canvas, frame, L);
    if (!L.history) return;
    L.bassLine ? drawNoteGrid(canvas, frame, L) : drawGrid(canvas, frame, L);
    drawSpan(canvas, frame, L);
}

// --- Live parts ---

namespace {

bool inTune(const TunerPicture::Frame& frame, double cents) { return std::fabs(cents) <= frame.settings.toleranceCents; }

pitch::Accidentals accidentals(const TunerPicture::Frame& frame) {
    return static_cast<pitch::Accidentals>(frame.settings.accidentals);
}

void drawHeader(Canvas& canvas, const TunerPicture::Frame& frame, const TunerLayout& L, const Snapshot& snap) {
    const uint32_t text = frame.colours[ColorText];
    const Rect h = L.headerRect;
    const double k = L.scale;
    if (!snap.hasNote) {
        drawInBox(canvas, "–", {h.x, h.y, 40, h.h}, {20 * k, Weight::Semibold}, {text, 0.25}, Align::Left);
        return;
    }
    const double a = snap.active ? 1.0 : 0.45;
    const Colour main{inTune(frame, snap.cents) ? frame.colours[ColorInTune] : text, a};
    const std::vector<TextRun> name = noteText(snap.note, accidentals(frame), 22 * k, main);
    const Size size = Canvas::textSize(name);
    canvas.drawText(name, {h.x + 2, h.y + (h.h - size.h) / 2});
    double x = h.x + size.w + 14 * k;
    drawInBox(canvas, centsText(snap.cents, snap.steady), {x, h.y, 70 * k, h.h}, monoFont(13 * k, Weight::Semibold), main,
              Align::Left);
    x += 74 * k;
    if (frame.settings.showHz) {
        drawInBox(canvas, hzText(snap.hz), {x, h.y, 84 * k, h.h}, monoFont(11 * k), {text, 0.6 * a}, Align::Left);
        x += 88 * k;
    }
    if (frame.settings.showSettled && snap.hasSettled) {
        drawInBox(canvas, "settled " + centsText(snap.settledCents, false), {x, h.y, 100 * k, h.h}, monoFont(11 * k),
                  {text, 0.8 * a}, Align::Left);
    }
}

// The bass line's latest note as a snapshot, for the strip above the history:
// what stands there is what is drawn below it.
Snapshot lastOf(const BassLine& bass, double now, double referenceHz) {
    Snapshot s;
    const auto& history = bass.history();
    const auto last = std::find_if(history.rbegin(), history.rend(), [](const BassReading& r) { return r.voiced(); });
    if (last == history.rend()) return s;
    const pitch::NearestNote nearest = pitch::nearestNote(last->hz, referenceHz);
    s.hasNote = true;
    s.active = now - last->time < BassLine::kWindowSeconds + kMaxGapSeconds;
    s.note = nearest.note;
    s.cents = nearest.cents;
    s.hz = last->hz;
    return s;
}

// The sticky zone: past +-50 a held note keeps its name up to +-70; the
// arc extends there, dotted, on the side in use only, at half the
// scale's angle per cent (TunerScale.h).
void drawStickyZone(Canvas& canvas, const TunerLayout& L, int side, uint32_t text) {
    const double r = L.radius;
    const auto cents = [&](int i) { return side * (kScaleCents + (kStickyCents - kScaleCents) * i / 24.0); };
    canvas.moveTo(L.arcPoint(cents(0), r));
    for (int i = 1; i <= 24; ++i) canvas.lineTo(L.arcPoint(cents(i), r));
    ui::Stroke dotted{{text, 0.45}};
    dotted.dash = 1;
    dotted.gap = 3;
    canvas.stroke(dotted);
    for (double c : {60.0, kStickyCents}) {
        canvas.moveTo(L.arcPoint(side * c, r));
        canvas.lineTo(L.arcPoint(side * c, r - (c == kStickyCents ? 7 : 4)));
    }
    canvas.stroke({{text, 0.45}});
    drawInBox(canvas, signedCents(side * static_cast<int>(kStickyCents)), arcLabelBox(L, side * kStickyCents),
              monoFont(9 * L.scale), {text, 0.45});
}

// A small triangle on the history's right edge at `y`.
void drawNow(Canvas& canvas, const TunerLayout& L, double y, Colour colour) {
    const double x = L.plot.maxX() + 1, h = 4 * L.scale;
    canvas.moveTo({x, y});
    canvas.lineTo({x + 1.5 * h, y - h});
    canvas.lineTo({x + 1.5 * h, y + h});
    canvas.closePath();
    canvas.fill(colour);
}

} // namespace

void TunerPicture::drawLive(Canvas& canvas, const Frame& frame, const TunerEngine& engine, const Rect& toolbar) {
    const TunerLayout L = layout(frame);
    const Snapshot snap = engine.snapshot();
    if (L.needle) drawNeedle(canvas, frame, L, snap);
    if (L.header) drawHeader(canvas, frame, L, L.bassLine ? lastOf(engine.bassLine(), snap.time, frame.settings.referenceHz()) : snap);
    if (L.history && L.bassLine) {
        drawBassLine(canvas, frame, L, engine.bassLine(), snap.time);
    } else if (L.history) {
        drawHistory(canvas, frame, L, engine, snap.time);
        // "Now" on the history's right edge, in the in-tune colour while in
        // tune, else the text colour.
        if (snap.active) {
            drawNow(canvas, L, L.historyY(snap.cents), {_needleTuned ? frame.colours[ColorInTune] : frame.colours[ColorText]});
        }
    }
    // The needle's scale, top right of its area; a click toggles it.
    _scaleTag = {};
    if (L.needle) {
        _scaleTag = drawCornerTag(canvas, L.needleScale == NeedleScale::Fine ? "FINE" : "LINEAR", L.needleRect,
                                  {frame.colours[ColorText], 0.8}, frame.colours[ColorBackground], toolbar);
    }
}

void TunerPicture::drawNeedle(Canvas& canvas, const Frame& frame, const TunerLayout& L, const Snapshot& snap) {
    const TunerSettings& s = frame.settings;
    const double r = L.radius;
    const uint32_t text = frame.colours[ColorText];
    const uint32_t tunedColour = frame.colours[ColorInTune], offColour = frame.colours[ColorOff];
    // In tune, with hysteresis: in within the tolerance, out a little past it.
    _needleTuned = snap.hasNote && std::fabs(snap.cents) <= s.toleranceCents + (_needleTuned ? kInTuneHysteresisCents : 0.0);
    const bool tuned = _needleTuned;
    // A note that stopped stays in place, dimmed.
    const double alpha = snap.active ? 1.0 : 0.35;

    // In tune: the 0 zone lights up in the in-tune colour.
    if (tuned && snap.active) {
        const double tol = s.toleranceCents;
        fillArcBand(canvas, L, -tol, tol, r - 12, r, {tunedColour, kZoneInTuneAlpha});
    }

    if (snap.hasNote && s.showSettled && snap.hasSettled) {
        // The settled value: a small mark just outside the arc.
        // Its width is an angle, the same on either scale (cents near 0
        // spread wide on the fine one).
        const double at = needleDegrees(snap.settledCents, L.needleScale);
        canvas.moveTo(L.anglePoint(at, r + 1));
        canvas.lineTo(L.anglePoint(at - kSettledMarkDegrees, r + 8));
        canvas.lineTo(L.anglePoint(at + kSettledMarkDegrees, r + 8));
        canvas.closePath();
        // Off pitch in the off-pitch colour, in tune in the in-tune one.
        canvas.fill({inTune(frame, snap.settledCents) ? tunedColour : offColour, alpha});
    }

    if (snap.hasNote) {
        for (int side : {-1, 1}) {
            const bool live = snap.cents * side > kScaleCents;
            const bool settled = s.showSettled && snap.hasSettled && snap.settledCents * side > kScaleCents;
            if (live || settled) drawStickyZone(canvas, L, side, text);
        }
        line(canvas, L.arcPoint(snap.cents, r * kNeedleInner), L.arcPoint(snap.cents, r + 3),
             {{tuned ? tunedColour : offColour, alpha}, std::max(2.0, r / 60), ui::Cap::Round});
    }

    // The note inside the arc, the readouts under it.
    const NeedleText t = needleText(r, L.scale);
    const double innerW = r * 1.1;
    const double y = L.pivot.y - t.top;
    const Rect line1{L.pivot.x - r, y + t.noteSize * 1.2, 2 * r, t.lineH}, line2 = line1.offset(0, t.lineH);
    const std::string reference = "A4 = " + numberText(s.referenceHz(), s.referenceTenths % 10 ? 1 : 0) + " Hz";
    const Font line2Font = monoFont(t.smallSize * 0.85);
    if (!snap.hasNote) {
        drawInBox(canvas, "–", {L.pivot.x - innerW / 2, y, innerW, t.noteSize * 1.2}, {t.noteSize, Weight::Semibold}, {text, 0.25});
        drawInBox(canvas, reference, line2, line2Font, {text, 0.45});
        return;
    }

    // Line 1: the main value bold and captioned, then the other one; live
    // shows a decimal only while the pitch holds still. Line 2: the main
    // value's frequency and A4's. Line 1 is made first so the neighbours'
    // cents can keep clear of it.
    const bool settledFirst = s.mainReadout == static_cast<int>(MainReadout::Settled) && snap.hasSettled;
    const double mainCents = settledFirst ? snap.settledCents : snap.cents;
    const Colour mainColour{tuned ? tunedColour : text, snap.active ? 1.0 : 0.45};
    std::vector<TextRun> values{
        {centsText(mainCents, !settledFirst && snap.steady), monoFont(t.smallSize * 1.15, Weight::Semibold), mainColour},
        {settledFirst ? " settled" : " live", monoFont(t.smallSize * 0.8), {text, 0.45}},
    };
    if (s.showSettled && (settledFirst || snap.hasSettled)) {
        const std::string other = settledFirst ? "live " + centsText(snap.cents, snap.steady)
                                               : "settled " + centsText(snap.settledCents, false);
        values.push_back({"    " + other, monoFont(t.smallSize), {text, snap.active ? 0.6 : 0.35}});
    }
    const Size valuesSize = Canvas::textSize(values);

    std::vector<TextRun> name = noteText(snap.note, accidentals(frame), t.noteSize, mainColour);
    Size nameSize = Canvas::textSize(name);
    if (nameSize.w > innerW) {
        name = noteText(snap.note, accidentals(frame), t.noteSize * innerW / nameSize.w, mainColour);
        nameSize = Canvas::textSize(name);
    }
    canvas.drawText(name, {L.pivot.x - nameSize.w / 2, y});

    // The neighbouring notes either side, on the big note's baseline:
    // dimmed, except the one the reading is nearer to while it is past
    // +-50 under the held name, lit in the off-pitch colour with its own
    // cents under it. A pitch class beside the note is enough: no octave.
    const double baseline = y + Canvas::fontHeight({t.noteSize, Weight::Semibold}).ascent;
    const Neighbour near = nearerNeighbour(snap.note, mainCents);
    for (int side : {-1, 1}) {
        const bool lit = snap.active && near.lit && near.note == snap.note + side;
        const Font font{std::round(t.noteSize * kNeighbourSize), lit ? Weight::Semibold : Weight::Regular};
        const ui::FontHeight height = Canvas::fontHeight(font);
        const std::string label = pitch::noteSymbolText(snap.note + side, accidentals(frame), false);
        const Size size = Canvas::textSize(label, font);
        const double cx = L.pivot.x + side * std::max(r * kNeighbourOffset, nameSize.w / 2 + size.w / 2 + 8);
        canvas.drawText(label, {cx - size.w / 2, baseline - height.ascent}, font,
                        lit ? Colour{offColour} : Colour{text, kNeighbourDim});
        if (!lit) continue;
        // Under the name; beside it, outwards, where that would run
        // into line 1.
        const Font centsFont = monoFont(t.smallSize * 0.85, Weight::Semibold);
        const std::string cents = centsText(near.cents, false);
        const Size cs = Canvas::textSize(cents, centsFont);
        Point at{cx - cs.w / 2, baseline + height.descent + 2};
        if (std::fabs(cx - L.pivot.x) - cs.w / 2 < valuesSize.w / 2 + 6) {
            at = {side < 0 ? cx - size.w / 2 - 4 - cs.w : cx + size.w / 2 + 4,
                  baseline - height.ascent + (height.ascent + height.descent - cs.h) / 2};
        }
        canvas.drawText(cents, at, centsFont, {offColour});
    }

    canvas.drawText(values, {L.pivot.x - valuesSize.w / 2, line1.y + (t.lineH - valuesSize.h) / 2});
    drawInBox(canvas, s.showHz ? hzText(settledFirst ? snap.settledHz : snap.hz) + "  ·  " + reference : reference, line2,
              line2Font, {text, 0.45});
}

// --- The history ---
//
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

namespace {

struct TracePoint {
    Point at;
    double cents;
    bool tuned;
    bool steep;   // the step from the previous point is steep
};
using Stretch = std::vector<TracePoint>;

// It holds the note long enough for its steep parts to show.
bool holdsNote(const Stretch& stretch, const HistoryRules& rules) {
    const auto held = std::count_if(stretch.begin(), stretch.end(), [](const TracePoint& p) { return !p.steep; });
    return held >= rules.minRun || rules.freeGlides;
}

// Each glide's whole span, whatever colours it crosses: the steep points in
// a row, with the point it starts from. 0 for the points that are not steep.
std::vector<double> glideSpans(const Stretch& stretch) {
    std::vector<double> spans(stretch.size(), 0.0);
    for (size_t from = 0; from < stretch.size();) {
        if (!stretch[from].steep) {
            ++from;
            continue;
        }
        size_t to = from;
        double lo = from > 0 ? stretch[from - 1].cents : stretch[from].cents, hi = lo;
        for (; to < stretch.size() && stretch[to].steep; ++to) {
            lo = std::min(lo, stretch[to].cents);
            hi = std::max(hi, stretch[to].cents);
        }
        for (; from < to; ++from) spans[from] = hi - lo;
    }
    return spans;
}

void drawStretch(Canvas& canvas, const Stretch& stretch, const HistoryRules& rules, const uint32_t* colours) {
    const bool glides = holdsNote(stretch, rules);
    const std::vector<double> spans = glideSpans(stretch);
    // Runs of one kind (colour, steepness), each joined to the previous point;
    // a glide's span is checked before it is drawn.
    bool previousDrawn = false;   // join to the run before only when it was drawn
    for (size_t a = 0, b = 0; a < stretch.size(); a = b) {
        const TracePoint& first = stretch[a];
        for (b = a + 1; b < stretch.size() && stretch[b].tuned == first.tuned && stretch[b].steep == first.steep;) ++b;
        const bool draw = !first.steep || (glides && spans[a] <= rules.maxGlideCents);
        if (draw) {
            Point last = a > 0 && previousDrawn ? stretch[a - 1].at : first.at;
            canvas.moveTo(last);
            for (size_t k = a; k < b; ++k) {
                const Point q = stretch[k].at;
                // Thin out points closer than half a pixel.
                if (k + 1 == b || std::fabs(q.x - last.x) >= 0.5 || std::fabs(q.y - last.y) >= 1.0) {
                    canvas.lineTo(q);
                    last = q;
                }
            }
            canvas.stroke({{first.tuned ? colours[ColorInTune] : colours[ColorOff], first.steep ? kSteepAlpha : 1.0},
                           first.steep ? kSteepWidth : 1.6, ui::Cap::Round, ui::Join::Round});
        }
        previousDrawn = draw;
    }
}

} // namespace

void TunerPicture::drawHistory(Canvas& canvas, const Frame& frame, const TunerLayout& L, const TunerEngine& engine, double now) {
    const Rect p = L.plot;
    const double span = L.historySeconds;
    const double oldest = now - span;
    const auto xAt = [&](double t) { return p.maxX() - (now - t) / span * p.w; };
    const uint32_t text = frame.colours[ColorText];
    const auto& segments = engine.segments();
    const HistoryRules rules = historyRules(static_cast<HistoryDetail>(frame.settings.historyDetail));

    std::set<uint32_t> drawn;    // notes with a line
    std::vector<Stretch> kept;   // the stretches to draw
    Stretch stretch;
    uint32_t stretchSegment = 0;
    const auto flush = [&] {
        const auto segment = std::find_if(segments.begin(), segments.end(), [&](const Segment& s) { return s.id == stretchSegment; });
        if (stretch.size() >= static_cast<size_t>(rules.minRun) && segment != segments.end() &&
            segment->confident >= rules.minConfident) {
            if (holdsNote(stretch, rules)) drawn.insert(stretchSegment);
            kept.push_back(std::move(stretch));
        }
        stretch.clear();
    };
    double lastTime = 0;
    for (const Reading& r : engine.history()) {
        if (r.time < oldest) continue;
        if (!r.confident() || std::fabs(r.cents) > kStickyCents) {
            flush();
            continue;
        }
        const bool joined = !stretch.empty() && r.segment == stretchSegment && r.time - lastTime <= kMaxGapSeconds &&
                            std::fabs(r.cents - stretch.back().cents) <= kMaxStepCents;
        if (!joined) flush();
        stretchSegment = r.segment;
        // Steep: the average step over the last kSteepReadings (fewer at a
        // stretch's start).
        bool steep = false;
        if (joined) {
            const size_t back = std::min(kSteepReadings, stretch.size());
            const double from = stretch[stretch.size() - back].cents;
            steep = std::fabs(r.cents - from) / static_cast<double>(back) > kSteepStepCents;
        }
        stretch.push_back({{xAt(r.time), L.historyY(r.cents)}, r.cents, inTune(frame, r.cents), steep});
        lastTime = r.time;
    }
    flush();
    const auto shown = [&](const Segment& s) { return drawn.count(s.id) > 0 && s.end >= oldest; };
    _drawnBeyond = std::any_of(segments.begin(), segments.end(), [&](const Segment& s) {
        return shown(s) && s.hasSettled && std::fabs(s.settledCents) > kScaleCents;
    });

    {
        const Canvas::Scope scope(canvas);
        canvas.clip(p.inset(-1, -3));
        // Each drawn note's settled value, dashed, from the end of its attack
        // on: secondary to the trace, but easy to find.
        if (frame.settings.showSettled) {
            bool any = false;
            for (const Segment& s : segments) {
                if (!shown(s) || !s.hasSettled) continue;
                const double x0 = xAt(std::max(oldest, s.start + TunerEngine::kAttackSeconds)), x1 = xAt(s.end);
                if (x1 - x0 < 2) continue;
                const double y = std::round(L.historyY(s.settledCents)) + 0.5;
                canvas.moveTo({x0, y});
                canvas.lineTo({x1, y});
                any = true;
            }
            if (any) {
                canvas.stroke({{text, kSettledLineAlpha}, kSettledLineWidth, ui::Cap::Round, ui::Join::Round, 3, 3});
            }
        }
        for (const Stretch& st : kept) drawStretch(canvas, st, rules, frame.colours);
    }

    // Note labels, "E2 -3¢", above where each shown note starts, with a tick
    // down to the plot. The most recent note is highlighted; a label that
    // would run into the next one is left out (its tick stays).
    const Font font = monoFont(9 * L.scale, Weight::Semibold);
    const Segment* latest = nullptr;
    for (const Segment& s : segments) {
        if (shown(s)) latest = &s;
    }
    // The ticks' ends are round beside a needle that shows a note, as they
    // have always been drawn.
    const ui::Cap tickCap = L.needle && engine.snapshot().hasNote ? ui::Cap::Round : ui::Cap::Butt;
    double lastRight = std::numeric_limits<double>::lowest();
    for (size_t i = 0; i < segments.size(); ++i) {
        const Segment& s = segments[i];
        if (!shown(s)) continue;
        const double startX = xAt(s.start);
        const double x = std::max(startX, p.x);
        const bool current = &s == latest;
        if (x < lastRight + 6) continue;
        // Room up to where the next shown note starts.
        double limit = p.maxX();
        for (size_t j = i + 1; j < segments.size(); ++j) {
            if (drawn.count(segments[j].id)) {
                limit = std::min(limit, xAt(segments[j].start) - 6);
                break;
            }
        }
        const double cents = s.hasSettled ? s.settledCents : s.meanCents;
        const std::string label = pitch::noteSymbolText(s.note, accidentals(frame)) + " " + centsText(cents, false);
        const double w = Canvas::textSize(label, font).w;
        if (x + w > p.maxX() || x + w > limit + 2) continue;
        // The tick, where the note starts (when that is on screen), under
        // its label only.
        const bool startShown = startX >= p.x;
        if (startShown) {
            const double tx = std::round(startX) + 0.5;
            line(canvas, {tx, L.historyRect.y + L.historyTop - 3}, {tx, p.y + kLabelTickLength},
                 {{text, current ? 0.55 : 0.25}, 1.0, tickCap});
        }
        drawInBox(canvas, label, {x + (startShown ? 3 : 0), L.historyRect.y, w + 1, L.historyTop - 2}, font,
                  {current && inTune(frame, cents) ? frame.colours[ColorInTune] : text, current ? 1.0 : 0.55}, Align::Left);
        lastRight = x + w;
    }
}

// --- The bass line ---
//
// The strongest line of the bass against the notes up the side. Fainter where
// it is quieter, so that what carries the bass stands out. All in one colour:
// a slide passes every note in tune for a moment, which says nothing.

namespace {

// The line's opacity in this many steps, each step one stroke.
constexpr int kBassSteps = 4;
constexpr double kBassFaintest = 0.3;
constexpr double kBassWidth = 2.0;

} // namespace

void TunerPicture::drawBassLine(Canvas& canvas, const Frame& frame, const TunerLayout& L, const BassLine& bass, double now) {
    const Rect p = L.plot;
    const double edge = now - L.delay;   // the time at the plot's right edge
    const double perSecond = p.w / L.historySeconds;
    const double referenceHz = frame.settings.referenceHz();
    const auto at = [&](const BassReading& r) -> Point {
        return {p.maxX() - (edge - r.time) * perSecond, L.noteY(pitch::noteFromHz(r.hz, referenceHz))};
    };
    const auto step = [](const BassReading& r) {
        return std::clamp(static_cast<int>(std::ceil(r.strength * kBassSteps)), 1, kBassSteps);
    };
    const uint32_t colour = frame.colours[ColorInTune];
    const auto& history = bass.history();
    const double oldest = edge - L.historySeconds - 2.0 / perSecond;

    _lowestDrawn = 0;
    _highestDrawn = -1;
    const Canvas::Scope scope(canvas);
    canvas.clip(p);
    const auto begin = std::find_if(history.begin(), history.end(), [&](const BassReading& r) { return r.time >= oldest; });
    for (auto from = begin; from != history.end();) {
        auto to = from + 1;
        while (to != history.end() && to->line == from->line && to->voiced() == from->voiced()) ++to;
        // One cut off by the plot's left edge has been long enough before.
        const bool shown = from->voiced() && (from == begin || (to - 1)->time - from->time >= kBassMinLineSeconds);
        for (auto r = from; shown && r != to && r->time <= edge; ++r) {
            const double note = pitch::noteFromHz(r->hz, referenceHz);
            const bool first = _lowestDrawn > _highestDrawn;
            _lowestDrawn = first ? note : std::min(_lowestDrawn, note);
            _highestDrawn = first ? note : std::max(_highestDrawn, note);
        }
        for (auto a = from; shown && a != to;) {
            auto b = a + 1;
            while (b != to && step(*b) == step(*a)) ++b;
            Point last = at(*(a == from ? a : a - 1));
            canvas.moveTo(last);
            for (auto r = a; r != b; ++r) {
                const Point q = at(*r);
                // Thin out points closer than half a pixel.
                if (r + 1 != b && std::fabs(q.x - last.x) < 0.5 && std::fabs(q.y - last.y) < 1.0) continue;
                canvas.lineTo(q);
                last = q;
            }
            const double share = static_cast<double>(step(*a) - 1) / (kBassSteps - 1);
            canvas.stroke({{colour, kBassFaintest + (1.0 - kBassFaintest) * share}, kBassWidth, ui::Cap::Butt, ui::Join::Round});
            a = b;
        }
        from = to;
    }
}

} // namespace kathos::tuner
