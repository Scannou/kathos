//
//  MeterPicture.cpp
//  kathos-render (ported from foo_jl_levelmeter_mac MeterRenderer.mm)
//

#include "kathos/render/MeterPicture.h"

#include "kathos/render/TextBox.h"

#include <kathos/meter/MeterScale.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <initializer_list>
#include <string>
#include <utility>
#include <vector>

using namespace kathos::meter_layout;

namespace kathos::meter {

namespace {

using ui::Align;
using ui::Canvas;
using ui::Colour;
using ui::Font;
using ui::Point;
using ui::Size;
using ui::Weight;
using Rect = ui::Rect;   // not meter_layout's

constexpr double kPi = 3.14159265358979323846;

Rect toUi(const meter_layout::Rect &r) { return { r.x, r.y, r.w, r.h }; }

// On whole points: sharp, and what is drawn over a bar covers it to the edge.
Rect barRect(const meter_layout::Rect &r) {
    if (r.empty()) return {};
    const double x = std::round(r.x), y = std::round(r.y);
    return { x, y, std::max(1.0, std::round(r.x + r.w) - x), std::max(1.0, std::round(r.y + r.h) - y) };
}

void fillRounded(Canvas &canvas, const Rect &r, double radius, Colour c) {
    if (r.empty()) return;
    canvas.addRoundedRect(r, std::min({ radius, r.w / 2.0, r.h / 2.0 }));
    canvas.fill(c);
}

// --- Text ---

const char *const kNoValue = "–";

// One decimal with an explicit sign above zero ("+0.1", "−2.9"); "–" for none.
std::string formatSigned(double v, double floor = -99.0) {
    if (!std::isfinite(v) || v <= floor) return kNoValue;
    // Just over 0 dBFS still reads as over.
    if (std::fabs(v) < 0.05) return v > 0 ? "+0.0" : "0.0";
    return (v > 0 ? "+" : "") + ui::numberText(v, 1);
}

std::string formatLufs(double v) {
    if (!std::isfinite(v) || v <= -99.0) return kNoValue;
    if (std::fabs(v) < 0.05) return "0.0";
    return ui::numberText(v, 1);
}

std::string formatElapsed(double seconds) {
    const long s = std::max(0L, static_cast<long>(seconds));
    char text[48];
    if (s >= 3600) std::snprintf(text, sizeof text, "%ld:%02ld:%02ld", s / 3600, (s / 60) % 60, s % 60);
    else std::snprintf(text, sizeof text, "%02ld:%02ld", s / 60, s % 60);
    return text;
}

// Tabular figures so numbers do not jitter as they change.
Font numberFont(double size, Weight weight) { return { size, weight, true }; }

// Small caps-style label: tracked capitals.
ui::TextRun labelRun(std::string text, double t, Colour fg, Weight weight = Weight::Semibold, double tracking = 0.08) {
    Font font = numberFont(9.0 * t, weight);
    font.tracking = tracking * font.size;
    return { std::move(text), font, fg };
}

// A group header: the longest of `choices` that fits. Each choice is a
// main part and an optional lighter detail after it.
void drawHeader(Canvas &canvas, const Rect &box, Align align, const DisplaySettings &s,
                std::initializer_list<std::pair<std::string, std::string>> choices) {
    const Colour fg { s.palette.text, 0.6 };
    for (const auto &[main, detail] : choices) {
        std::vector<ui::TextRun> runs { labelRun(main, s.textScale, fg) };
        if (!detail.empty()) runs.push_back(labelRun(detail, s.textScale, fg, Weight::Regular, 0.02));
        if (drawIfFits(canvas, runs, box, align)) return;
    }
}

// --- Bars ---

struct Zones {
    double warnPos, overPos;   // 0..1 along the bar
    uint32_t safe, warn, over;
};

// The part of `bar` from position a to b (0 = floor end, 1 = top end).
Rect slice(const Rect &bar, bool vertical, double a, double b) {
    a = std::max(0.0, std::min(1.0, a));
    b = std::max(0.0, std::min(1.0, b));
    if (b <= a) return {};
    if (vertical) return { bar.x, bar.maxY() - b * bar.h, bar.w, (b - a) * bar.h };
    return { bar.x + a * bar.w, bar.y, (b - a) * bar.w, bar.h };
}

// Fill positions a..b of the bar in zone colours.
void fillZones(Canvas &canvas, const Rect &bar, bool vertical, double a, double b, const Zones &z) {
    const double edges[4] = { 0.0, z.warnPos, z.overPos, 1.0 };
    const uint32_t colors[3] = { z.safe, z.warn, z.over };
    for (int i = 0; i < 3; ++i) {
        const double lo = std::max(a, edges[i]), hi = std::min(b, edges[i + 1]);
        if (hi > lo) canvas.fillRect(slice(bar, vertical, lo, hi), { colors[i] });
    }
}

// Thin line across the bar at `pos`.
void drawMarker(Canvas &canvas, const Rect &bar, bool vertical, double pos, double thickness, Colour c) {
    pos = std::max(0.0, std::min(1.0, pos));
    if (vertical) {
        const double y = bar.maxY() - pos * bar.h;
        canvas.fillRect({ bar.x, std::min(bar.maxY() - thickness, std::max(bar.y, y - thickness / 2.0)), bar.w, thickness }, c);
    } else {
        const double x = bar.x + pos * bar.w;
        canvas.fillRect({ std::min(bar.maxX() - thickness, std::max(bar.x, x - thickness / 2.0)), bar.y, thickness, bar.h }, c);
    }
}

// LED look: background-coloured gaps across the lit part of the bar
// (5 on / 2 off along a horizontal bar, 3 / 2 up a vertical one); the empty
// track stays flat.
void drawSegmentGaps(Canvas &canvas, const Rect &bar, bool vertical, double upTo, Colour bg) {
    const Rect lit = slice(bar, vertical, 0.0, upTo);
    if (lit.empty()) return;
    std::vector<Rect> gaps;
    const double gap = 2.0;
    if (vertical) {
        const double period = 5.0;
        gaps.reserve(static_cast<size_t>(lit.h / period) + 2);
        for (double y = bar.maxY() - period; y > lit.y - gap; y -= period) {
            const double top = std::max(y, lit.y);
            gaps.push_back({ bar.x, top, bar.w, std::min(y + gap, lit.maxY()) - top });
        }
    } else {
        const double period = 7.0;
        gaps.reserve(static_cast<size_t>(lit.w / period) + 2);
        for (double x = bar.x + period - gap; x < lit.maxX(); x += period) {
            gaps.push_back({ x, bar.y, std::min(x + gap, lit.maxX()) - x, bar.h });
        }
    }
    canvas.fillRects(gaps.data(), gaps.size(), bg);
}

// Positions (0..1) of what one bar shows.
struct BarPositions {
    double solid;      // main fill: RMS, or the loudness
    double light;      // thin bar behind it: the peak; <= solid for none
    double hold;       // white marker; 0 for none
    double headroom;   // tint from here to the end (the overs above 0 dBFS); >= 1 for none
};

// The empty bar, within its rounded outline.
void drawTrack(Canvas &canvas, const Rect &bar, bool vertical, double headroom, const Palette &p) {
    canvas.fillRect(bar, { p.text, p.dark ? 0.05 : 0.08 });
    if (headroom < 1.0) canvas.fillRect(slice(bar, vertical, headroom, 1.0), { p.over, 0.16 });
}

// The peak: a thin bar, about 36% of the thickness, behind the RMS.
Rect peakColumn(const Rect &bar, bool vertical) {
    return vertical ? bar.inset(std::floor(bar.w * 0.32), 0) : bar.inset(0, std::floor(bar.h * 0.32));
}

// LED bars are drawn the other way round: lit from end to end in the still
// layer, and what is not lit is covered in the live one. Their gaps, hundreds
// of rectangles on a long bar, are then not drawn again every frame. Covering
// takes an opaque background.
bool coversUnlit(const DisplaySettings &s) { return s.segments && (s.palette.background >> 24) == 0xFF; }

void drawLitBar(Canvas &canvas, const Rect &bar, bool vertical, const Zones &z, const DisplaySettings &s) {
    const Canvas::Scope scope(canvas);
    canvas.addRoundedRect(bar, 2.0);
    canvas.clip();
    fillZones(canvas, bar, vertical, 0.0, 1.0, z);
    drawSegmentGaps(canvas, bar, vertical, 1.0, { s.palette.background });
}

// Over drawLitBar(): what drawBar() would leave to be seen.
void coverUnlit(Canvas &canvas, const Rect &bar, bool vertical, const BarPositions &v, const DisplaySettings &s) {
    const Rect column = peakColumn(bar, vertical);
    const double solid = std::clamp(v.solid, 0.0, 1.0), light = std::clamp(std::max(v.light, v.solid), 0.0, 1.0);
    // Past the peak, and beside it from where the RMS ends.
    const Rect past = slice(bar, vertical, light, 1.0), unlit = slice(bar, vertical, solid, 1.0);
    Rect sides[2] = { unlit, unlit };
    if (vertical) {
        sides[0].w = column.x - bar.x;
        sides[1].x = column.maxX();
        sides[1].w = bar.maxX() - column.maxX();
    } else {
        sides[0].h = column.y - bar.y;
        sides[1].y = column.maxY();
        sides[1].h = bar.maxY() - column.maxY();
    }
    // The background first, over the outline's corners too. The two overlap where
    // the peak ends, between two points mostly: soft edges side by side would let
    // the lit bar through.
    const Colour background { s.palette.background };
    if (light > solid) canvas.fillRects(sides, 2, background);
    canvas.fillRect(past, background);

    // Then the empty bar, there only.
    const Canvas::Scope scope(canvas);
    canvas.addRoundedRect(bar, 2.0);
    canvas.clip();
    const Rect beside = slice(bar, vertical, solid, light);
    Rect parts[3] = { past, sides[0], sides[1] };
    for (int i = 1; i < 3; ++i) {
        if (vertical) { parts[i].y = beside.y; parts[i].h = beside.h; }
        else { parts[i].w = beside.w; }
    }
    canvas.clip(parts, 3);
    drawTrack(canvas, bar, vertical, v.headroom, s.palette);
}

void drawBar(Canvas &canvas, const Rect &bar, bool vertical, const BarPositions &v, const Zones &z,
             const DisplaySettings &s) {
    const Palette &p = s.palette;
    if (coversUnlit(s)) coverUnlit(canvas, bar, vertical, v, s);
    const Canvas::Scope scope(canvas);
    canvas.addRoundedRect(bar, 2.0);
    canvas.clip();
    if (!coversUnlit(s)) {
        drawTrack(canvas, bar, vertical, v.headroom, p);
        const Rect column = peakColumn(bar, vertical);
        if (v.light > v.solid) fillZones(canvas, column, vertical, 0.0, v.light, z);
        if (v.solid > 0) fillZones(canvas, bar, vertical, 0.0, v.solid, z);
        if (s.segments) {
            const Colour bg { p.background | 0xFF000000u };
            drawSegmentGaps(canvas, bar, vertical, v.solid, bg);
            if (v.light > v.solid) drawSegmentGaps(canvas, column, vertical, v.light, bg);
        }
    }
    if (v.hold > 0) drawMarker(canvas, bar, vertical, v.hold, 2.0, { p.text });
}

// --- Scales ---

void drawScaleTicks(Canvas &canvas, const Rect &area, bool vertical, const BarScale &scale, const DisplaySettings &s,
                    bool bothSides) {
    const double ts = s.textScale;
    const Font font = numberFont(9.0 * ts, Weight::Regular);
    const Colour fg { s.palette.text, 0.6 };
    // Ticks are as bright as the numbers from the first number on, and fainter
    // before it: how Core Graphics drew them, text leaving its colour behind.
    Colour tickColour { s.palette.text, 0.3 };
    const double length = vertical ? area.h : area.w;
    const double labelPx = (vertical ? 12.0 : 26.0) * ts;
    // End labels are pulled inside the scale; skip any that would then
    // overlap the label drawn before them.
    Rect lastLabel;
    const auto place = [&](const Rect &box) {
        const Rect text = vertical ? box.inset(0, 1) : box.inset(3, 0);
        if (!lastLabel.empty() && text.intersects(lastLabel)) return false;
        lastLabel = text;
        return true;
    };
    for (const BarScale::Tick &t : scale.ticks(length, labelPx)) {
        const std::string label = (t.label > 0 ? "+" : "") + ui::numberText(t.label, 0);
        const double tick = t.major ? 3.0 : 2.0;
        if (vertical) {
            const double y = std::round(area.maxY() - t.pos * length);
            canvas.fillRect({ area.x, y - 0.5, tick, 1.0 }, tickColour);
            if (bothSides) canvas.fillRect({ area.maxX() - tick, y - 0.5, tick, 1.0 }, tickColour);
            if (t.major) {
                const double boxH = 12.0 * ts;
                Rect box { area.x + (bothSides ? 3 : 4), y - boxH / 2, area.w - (bothSides ? 6 : 4), boxH };
                // Keep the end labels inside the scale.
                box.y = std::max(area.y - boxH / 2, std::min(area.maxY() - boxH * 0.67, box.y));
                if (place(box)) {
                    drawInBox(canvas, label, box, font, fg, bothSides ? Align::Centre : Align::Left);
                    tickColour = fg;
                }
            }
        } else {
            const double x = std::round(area.x + t.pos * length);
            canvas.fillRect({ x - 0.5, area.y, 1.0, tick }, tickColour);
            if (bothSides) canvas.fillRect({ x - 0.5, area.maxY() - tick, 1.0, tick }, tickColour);
            if (t.major) {
                Rect box { x - 14 * ts, area.y, 28 * ts, area.h };
                box.x = std::max(area.x - 4, std::min(area.maxX() - 24 * ts, box.x));
                if (place(box)) {
                    drawInBox(canvas, label, box, font, fg);
                    tickColour = fg;
                }
            }
        }
    }
}

// The LUFS scale: ticks on the side facing the bars, the target in bold.
void drawLoudnessTicks(Canvas &canvas, const Rect &area, bool vertical, const LoudnessScale &scale,
                       const DisplaySettings &s) {
    const double ts = s.textScale;
    const Palette &p = s.palette;
    const double length = vertical ? area.h : area.w;
    const double labelPx = (vertical ? 12.0 : 26.0) * ts;
    for (const LoudnessScale::Tick &t : scale.ticks(length, labelPx)) {
        // Whole numbers: the scale's steps and the targets on offer.
        const std::string label = std::fabs(t.lufs) < 0.05 ? "0" : ui::numberText(t.lufs, 0);
        const Font font = numberFont(9.0 * ts, t.target ? Weight::Bold : Weight::Regular);
        const Colour fg { p.text, t.target ? 1.0 : 0.6 }, tickColour { p.text, t.target ? 1.0 : 0.3 };
        if (vertical) {
            const double y = std::round(area.maxY() - t.pos * length);
            canvas.fillRect({ area.x, y - 0.5, 3.0, 1.0 }, tickColour);
            const double boxH = 12.0 * ts;
            Rect box { area.x + 4, y - boxH / 2, area.w - 4, boxH };
            box.y = std::max(area.y - boxH / 2, std::min(area.maxY() - boxH * 0.67, box.y));
            drawInBox(canvas, label, box, font, fg, Align::Left);
        } else {
            const double x = std::round(area.x + t.pos * length);
            canvas.fillRect({ x - 0.5, area.y, 1.0, 3.0 }, tickColour);
            Rect box { x - 14 * ts, area.y + 2, 28 * ts, area.h - 2 };
            box.x = std::max(area.x - 4, std::min(area.maxX() - 24 * ts, box.x));
            drawInBox(canvas, label, box, font, fg);
        }
    }
}

// --- Figures ---

// Correlation (-1..+1) or balance (L..R) row: name, bar from the centre,
// value.
void drawStereoRow(Canvas &canvas, const Rect &row, double value, bool silent, bool balance, const DisplaySettings &s) {
    const Palette &p = s.palette;
    const double t = s.textScale;
    const Colour dim { p.text, 0.6 };
    const double nameW = 34.0 * t, valueW = 42.0 * t;
    drawIfFits(canvas, { labelRun(balance ? "BAL" : "CORR", t, dim) }, { row.x, row.y, nameW, row.h }, Align::Left);
    double x0 = row.x + nameW, x1 = row.maxX() - valueW - 6.0;
    // End marks where the row is long enough.
    if (x1 - x0 > 150.0 * t) {
        const double endW = 16.0 * t;
        const Font font = numberFont(9.0 * t, Weight::Regular);
        drawInBox(canvas, balance ? "L" : "−1", { x0, row.y, endW, row.h }, font, dim, Align::Left);
        drawInBox(canvas, balance ? "R" : "+1", { x1 - endW, row.y, endW, row.h }, font, dim, Align::Right);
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
    const double barH = 6.0;
    const Rect track { x0, std::round(row.midY() - barH / 2.0), std::max(0.0, x1 - x0), barH };
    fillRounded(canvas, track, 3.0, { p.text, p.dark ? 0.07 : 0.10 });
    const double mid = std::round(track.midX());
    if (!silent) {
        const double x = mid + v * track.w / 2.0;
        fillRounded(canvas, { std::min(mid, x), track.y, std::max(2.0, std::fabs(x - mid)), barH }, 3.0, { c });
    }
    canvas.fillRect({ mid - 0.5, track.y - 3, 1, barH + 6 }, { p.text, 0.35 });

    std::string text;
    if (silent) {
        text = kNoValue;
    } else if (balance) {
        text = std::fabs(value) < 0.05 ? "0.0" : ui::numberText(std::fabs(value), 1) + (value < 0 ? " L" : " R");
    } else {
        text = std::fabs(value) < 0.005 ? "0.00" : (value > 0 ? "+" : "") + ui::numberText(value, 2);
    }
    drawInBox(canvas, text, { row.maxX() - valueW, row.y, valueW, row.h }, numberFont(12.0 * t, Weight::Semibold),
              balance || silent ? Colour { p.text, 0.95 } : Colour { c }, Align::Right);
}

// Compact figures: one name, number and unit in a row.
void drawStatCell(Canvas &canvas, const Rect &cell, const std::string &label, const std::string &value,
                  const std::string &unit, Colour valueColor, const DisplaySettings &s) {
    const double t = s.textScale;
    const Colour dim { s.palette.text, 0.6 };
    const double labelW = 24.0 * t, unitW = 30.0 * t;
    drawInBox(canvas, label, { cell.x, cell.y, labelW, cell.h }, { 8.5 * t, Weight::Semibold }, dim, Align::Left);
    drawInBox(canvas, value, { cell.x + labelW, cell.y, cell.w - labelW - unitW, cell.h },
              numberFont(11.0 * t, Weight::Semibold), valueColor, Align::Right);
    drawInBox(canvas, unit, { cell.maxX() - unitW + 3, cell.y, unitW - 3, cell.h }, { 8.0 * t }, dim, Align::Left);
}

// Large figures: a name above a number with its unit.
void drawFigure(Canvas &canvas, const Rect &cell, const std::string &name, const std::string &value,
                const std::string &unit, Colour valueColor, double valueSize, const DisplaySettings &s) {
    const double t = s.textScale;
    const Colour dim { s.palette.text, 0.6 };
    const double nameH = 12.0 * t;
    drawIfFits(canvas, { labelRun(name, t, dim) }, { cell.x, cell.y, cell.w, nameH }, Align::Left);
    const Font valueFont = numberFont(valueSize, Weight::Semibold);
    const Font unitFont { std::max(9.0 * t, valueSize * 0.36) };
    const Rect box { cell.x, cell.y + nameH, cell.w, cell.h - nameH };
    if (!drawIfFits(canvas, { { value, valueFont, valueColor }, { " " + unit, unitFont, dim } }, box, Align::Left)) {
        drawInBox(canvas, value, box, valueFont, valueColor, Align::Left);
    }
}

// PSR uses the same label and number styling as the stereo rows, but has no
// bar and no plus sign: it is a difference in LU, not a level to max out.
void drawPsrRow(Canvas &canvas, const Rect &row, const Snapshot &snap, const DisplaySettings &s) {
    const Palette &p = s.palette;
    const double t = s.textScale;
    const Colour dim { p.text, 0.6 };
    const double nameW = 34.0 * t, valueW = 56.0 * t;
    drawIfFits(canvas, { labelRun("PSR", t, dim) }, { row.x, row.y, nameW, row.h }, Align::Left);
    const double value = std::fabs(snap.psrDb) < 0.05 ? 0.0 : snap.psrDb;
    const std::string text = snap.psrValid ? ui::numberText(value, 1) + " LU" : kNoValue;
    drawInBox(canvas, text, { row.maxX() - valueW, row.y, valueW, row.h },
              numberFont(12.0 * t, Weight::Semibold), { p.text, 0.95 }, Align::Right);
}

using HistoryPoints = std::array<Point, LoudnessHistory::kCapacity + 1>;

double historyY(double value, double target, const Rect &area) {
    const double low = target - 14.0, high = target + 10.0;
    const double v = std::clamp(value, low, high);
    return area.maxY() - (v - low) / (high - low) * area.h;
}

// Right-align the fixed 60 s window. The current ST value is an additional
// endpoint at the right edge; while frozen it is the last valid value.
size_t makeHistoryPoints(const LoudnessHistory &history, const Rect &area, double target, HistoryPoints &out) {
    const size_t n = history.size();
    if (n == 0 && !history.hasCurrent()) return 0;
    const double step = area.w / static_cast<double>(LoudnessHistory::kCapacity);
    // About one per point of width: more cannot be seen, a loudness over 3 s
    // moves slowly. Always the same samples, or the trace would shimmer as it
    // moves on.
    const auto every = static_cast<uint64_t>(std::max(1.0, std::floor(1.0 / step + 1e-9)));
    const uint64_t oldest = history.pushed() - n;
    size_t count = 0;
    for (size_t i = 0; i < n; ++i) {
        if (i > 0 && (oldest + i) % every != 0) continue;
        out[count++] = { area.maxX() - static_cast<double>(n - i) * step, historyY(history.at(i), target, area) };
    }
    out[count++] = { area.maxX(), historyY(history.hasCurrent() ? history.current() : history.latest(), target, area) };
    return count;
}

// The line is drawn whole, once for each side of the target and clipped there:
// this is done on every frame, and a path of hundreds of pieces, one per sample,
// cost several times all the rest of the meter.
void drawHistoryTrace(Canvas &canvas, const Rect &area, const Snapshot &snap, const DisplaySettings &s) {
    if (area.empty()) return;
    const Palette &p = s.palette;
    const double targetY = std::round(historyY(s.loudnessTarget, s.loudnessTarget, area));
    HistoryPoints points;
    const size_t count = makeHistoryPoints(snap.history, area, s.loudnessTarget, points);
    const auto end = points.begin() + static_cast<std::ptrdiff_t>(count);
    const auto [top, bottom] = std::minmax_element(points.begin(), end, [](Point a, Point b) { return a.y < b.y; });

    struct Side {
        Rect clip;
        uint32_t colour;
        bool reached;
    };
    const Side sides[2] = {
        { { area.x, targetY, area.w, area.maxY() - targetY }, p.loudness, count > 0 && bottom->y >= targetY },
        { { area.x, area.y, area.w, targetY - area.y }, p.warn, count > 0 && top->y < targetY },
    };
    const auto line = [&] {
        canvas.moveTo(points[0]);
        for (size_t i = 1; i < count; ++i) canvas.lineTo(points[i]);
    };

    // Between the trace and the target.
    for (const Side &side : sides) {
        if (!side.reached || count < 2) continue;
        const Canvas::Scope scope(canvas);
        canvas.clip(side.clip);
        line();
        canvas.lineTo({ points[count - 1].x, targetY });
        canvas.lineTo({ points[0].x, targetY });
        canvas.closePath();
        canvas.fill({ side.colour, 0.16 });
    }
    canvas.fillRect({ area.x, targetY - 0.5, area.w, 1.0 }, { p.text, 0.35 });
    for (const Side &side : sides) {
        if (!side.reached) continue;
        const Canvas::Scope scope(canvas);
        canvas.clip(side.clip);
        if (count == 1) {
            canvas.fillEllipse({ points[0].x - 1.5, points[0].y - 1.5, 3.0, 3.0 }, { side.colour });
            continue;
        }
        line();
        canvas.stroke({ { side.colour }, 1.4, ui::Cap::Butt, ui::Join::Round });
    }
}

// The loudness where the mouse is over the trace, in place of its name: a line
// there, a dot on the trace, and how far back it is. False where the trace has
// not got to yet.
bool drawHistoryValue(Canvas &canvas, const Rect &name, const Rect &plot, double mouseX, const LoudnessHistory &history,
                      const DisplaySettings &s) {
    const Palette &p = s.palette;
    const double t = s.textScale;
    const double step = plot.w / static_cast<double>(LoudnessHistory::kCapacity);
    const auto back = static_cast<size_t>(std::max(0.0, std::round((plot.maxX() - mouseX) / step)));
    if (back > history.size() || (back == 0 && !history.hasCurrent())) return false;
    const double value = back == 0 ? history.current() : history.at(history.size() - back);
    const Point at { plot.maxX() - static_cast<double>(back) * step, historyY(value, s.loudnessTarget, plot) };
    const Colour colour = value > s.loudnessTarget ? Colour { p.warn } : Colour { p.text, 0.95 };
    canvas.fillRect({ at.x - 0.5, plot.y, 1.0, plot.h }, { p.text, 0.35 });
    canvas.fillEllipse({ at.x - 2.5, at.y - 2.5, 5.0, 5.0 }, colour);

    const Colour dim { p.text, 0.6 };
    const ui::TextRun number { formatLufs(value), numberFont(11.0 * t, Weight::Semibold), colour };
    const ui::TextRun unit { " LUFS", { 8.0 * t }, dim };
    const double seconds = static_cast<double>(back) * LoudnessHistory::kSampleSeconds;
    const ui::TextRun when { "   −" + ui::numberText(seconds, 0) + " s", numberFont(9.0 * t, Weight::Regular), dim };
    if (!drawIfFits(canvas, { number, unit, when }, name, Align::Left)) drawIfFits(canvas, { number }, name, Align::Left);
    return true;
}

// The reset button: a rounded square with a circular arrow.
void drawResetButton(Canvas &canvas, const Rect &r, const Palette &p) {
    const Rect edge = r.inset(0.5, 0.5);
    canvas.addRoundedRect(edge, 5);
    canvas.fill({ p.text, p.dark ? 0.05 : 0.06 });
    canvas.addRoundedRect(edge, 5);
    canvas.stroke({ { p.text, 0.14 } });

    const double cx = r.midX(), cy = r.midY(), rad = r.w * 0.24;
    const ui::Stroke line { { p.text, 0.75 }, 1.5, ui::Cap::Round, ui::Join::Round };
    // Arc from the top-left round to the left.
    const double a0 = -kPi * 0.75, a1 = kPi * 0.95;
    canvas.addArc({ cx, cy }, rad, a0, a1);
    canvas.stroke(line);
    // Arrow head at the start of the arc, pointing back along it.
    const Point tip { cx + rad * std::cos(a0), cy + rad * std::sin(a0) };
    const double h = rad * 0.7;
    canvas.moveTo({ tip.x - h, tip.y });
    canvas.lineTo(tip);
    canvas.lineTo({ tip.x, tip.y - h });
    canvas.stroke(line);
}

} // namespace

// --- Entry points ---

void MeterPicture::draw(Canvas &canvas, Size size, const DisplaySettings &s, const Snapshot &snap, Pass pass) {
    _size = size;
    _analog = s.style == MeterStyle::Analog;
    if (pass == Pass::Overlay && !_analog) return;  // the bars have nothing above them
    if (pass == Pass::Static && (s.palette.background >> 24) != 0) {
        canvas.fillRect({ 0, 0, size.w, size.h }, { s.palette.background });
    }
    if (_analog) drawAnalog(canvas, s, snap, pass);
    else drawDigital(canvas, s, snap, pass);
}

HitArea MeterPicture::hitTest(Point p) const {
    if (_analog) return Rect { 0, 0, _size.w, _size.h }.contains(p) ? HitArea::Peaks : HitArea::None;
    const auto in = [&](const meter_layout::Rect &r) { return !r.empty() && toUi(r).inset(-3, -3).contains(p); };
    if (in(_layout.reset)) return HitArea::Reset;
    if (in(_layout.clip[0]) || in(_layout.clip[1])) return HitArea::Peaks;
    // Not the trace: looking up a value there should not end the measurement.
    if (in(_layout.history)) return HitArea::None;
    if (in(_layout.stats) || in(_layout.psr) ||
        in(_layout.bar[BarM]) || in(_layout.bar[BarS]) ||
        in(_layout.readout[BarM]) || in(_layout.readout[BarS])) return HitArea::Loudness;
    if (in(_layout.bar[BarL]) || in(_layout.bar[BarR]) || in(_layout.readout[BarL]) ||
        in(_layout.readout[BarR]) || in(_layout.scale)) return HitArea::Peaks;
    return HitArea::None;
}

Rect MeterPicture::historyArea() const { return _analog ? Rect {} : toUi(_layout.historyPlot); }

Rect MeterPicture::dividerArea() const {
    if (_analog || _layout.divider.empty() || _layout.maxFiguresSize <= _layout.minFiguresSize) return {};
    return _layout.vertical ? toUi(_layout.divider).inset(0.0, -5.0) : toUi(_layout.divider).inset(-5.0, 0.0);
}

// --- Digital ---

void MeterPicture::drawDigital(Canvas &canvas, const DisplaySettings &s, const Snapshot &snap, Pass pass) {
    const Palette &p = s.palette;
    Input in;
    in.width = _size.w;
    in.height = _size.h;
    in.orientation = s.orientation;
    in.readouts = s.showReadouts;
    in.loudness = s.showLoudness;
    in.correlation = s.showCorrelation;
    in.balance = s.showBalance;
    in.history = s.showHistory;
    in.compact = s.compactFigures;
    in.elapsed = s.showElapsed;
    in.text = s.textScale;
    in.figuresWidth = s.figuresWidth;
    in.figuresHeight = s.figuresHeight;
    _layout = layout(in);
    const Result &L = _layout;
    const bool vertical = L.vertical;
    const double t = s.textScale;

    // dBFS shows overs up to +3; K-system scales already run above their reference.
    const bool dbfs = s.scale == ScaleType::Dbfs;
    const BarScale levelScale(s.floorDb, s.spacing, s.kReference(), dbfs ? 3.0 : 0.0);
    const LoudnessScale loudScale(s.loudnessTarget);

    const double headroom = dbfs ? levelScale.position(0.0) : 2.0;
    const Zones levelZones { levelScale.position(s.warnStart()), levelScale.position(s.overStart()), p.safe, p.warn, p.over };
    // Loudness bars: their own colour up to the target, warning colour above.
    const double targetPos = loudScale.position(s.loudnessTarget);
    const Zones loudZones { targetPos, 2.0, p.loudness, p.warn, p.over };

    if (pass == Pass::Static) {
        const Colour faint { p.text, 0.6 };
        if (coversUnlit(s)) {
            for (int i = 0; i < BarCount; ++i) {
                if (!L.bar[i].empty()) drawLitBar(canvas, barRect(L.bar[i]), vertical, i <= BarR ? levelZones : loudZones, s);
            }
        }
        if (!L.scale.empty()) drawScaleTicks(canvas, toUi(L.scale), vertical, levelScale, s, true);
        if (!L.loudnessScale.empty()) drawLoudnessTicks(canvas, toUi(L.loudnessScale), vertical, loudScale, s);
        if (!L.divider.empty()) canvas.fillRect(toUi(L.divider), { p.text, p.dark ? 0.10 : 0.14 });

        // Group headers
        const std::string kName = "K−" + std::to_string(static_cast<int>(-s.kReference()));
        const Align headerAlign = vertical ? Align::Centre : Align::Left;
        if (!L.header[0].empty()) {
            drawHeader(canvas, toUi(L.header[0]), headerAlign, s, { { "PEAK · " + (dbfs ? "dBFS" : kName), {} }, { "PEAK", {} } });
        }
        if (!L.header[1].empty()) {
            if (vertical) {
                drawHeader(canvas, toUi(L.header[1]), headerAlign, s, { { "LOUDNESS · LUFS", {} }, { "LOUDNESS", {} }, { "LUFS", {} } });
            } else {
                const std::string target = " — target " + ui::numberText(static_cast<int>(s.loudnessTarget), 0) + " LUFS";
                drawHeader(canvas, toUi(L.header[1]), headerAlign, s,
                           { { "LOUDNESS · LUFS", target }, { "LOUDNESS · LUFS", {} }, { "LOUDNESS", {} } });
            }
        }
        if (!L.columnHeader[0].empty()) drawHeader(canvas, toUi(L.columnHeader[0]), Align::Right, s, { { "HOLD", {} } });
        if (!L.columnHeader[1].empty()) drawHeader(canvas, toUi(L.columnHeader[1]), Align::Right, s, { { "NOW", {} } });

        // Row and column names
        static constexpr const char *kNames[BarCount] = { "L", "R", "MOM", "ST" };
        for (int i = 0; i < BarCount; ++i) {
            if (L.label[i].empty() || L.bar[i].empty()) continue;
            // Names shrink with a short row, and give up below legible.
            const double size = std::min(11.0 * t, L.label[i].h * 0.85);
            if (size < 6.5) continue;
            drawInBox(canvas, kNames[i], toUi(L.label[i]), { size, Weight::Semibold }, { p.text, 0.78 },
                      vertical ? Align::Centre : Align::Left);
        }
        const Font unitFont { 9 * t };
        if (!L.scaleUnit[0].empty()) drawInBox(canvas, dbfs ? "dB" : kName, toUi(L.scaleUnit[0]), unitFont, faint);
        if (!L.scaleUnit[1].empty()) drawInBox(canvas, "LUFS", toUi(L.scaleUnit[1]), unitFont, faint);
        return;
    }

    // Level bars: thick RMS, thin peak behind it, white hold marker.
    for (int c = 0; c < 2; ++c) {
        if (L.bar[c].empty()) continue;
        const ChannelReading &r = snap.ch[c];
        BarPositions v { 0.0, 0.0, levelScale.position(r.holdDb), headroom };
        switch (s.barMode) {
            case BarMode::Peak: v.solid = levelScale.position(r.peakDb); break;
            case BarMode::Rms:  v.solid = levelScale.position(r.rmsDb); v.hold = 0.0; break;
            default:            v.solid = levelScale.position(r.rmsDb); v.light = levelScale.position(r.peakDb); break;
        }
        drawBar(canvas, barRect(L.bar[c]), vertical, v, levelZones, s);
    }
    // Loudness bars with the target line.
    for (int i = BarM; i <= BarS; ++i) {
        if (L.bar[i].empty()) continue;
        const double lufs = i == BarM ? snap.momentary : snap.shortTerm;
        const BarPositions v { std::isfinite(lufs) ? loudScale.position(lufs) : 0.0, 0.0, 0.0, 2.0 };
        drawBar(canvas, barRect(L.bar[i]), vertical, v, loudZones, s);
        drawMarker(canvas, barRect(L.bar[i]), vertical, targetPos, 1.0, { p.text, 0.7 });
    }

    // Clip pips: latched until clicked.
    for (int c = 0; c < 2; ++c) {
        if (L.clip[c].empty() || L.bar[c].empty()) continue;
        fillRounded(canvas, toUi(L.clip[c]), 2.0,
                    snap.ch[c].clip ? Colour { p.over } : Colour { p.text, p.dark ? 0.10 : 0.14 });
    }

    // Readouts: the held peak for L / R (as the white marker shows), the
    // current loudness for MOM / ST.
    const Colour fg { p.text, 0.95 };
    const Font readoutFont = numberFont(13 * t, Weight::Semibold);
    for (int i = 0; i < BarCount; ++i) {
        if (L.readout[i].empty() || L.bar[i].empty()) continue;
        const Align align = vertical ? Align::Centre : Align::Right;
        if (i <= BarR) {
            const ChannelReading &r = snap.ch[i];
            const double shown = s.barMode == BarMode::Rms ? r.rmsDb : r.holdDb;
            drawInBox(canvas, formatSigned(shown, s.floorDb - 0.05), toUi(L.readout[i]), readoutFont,
                      shown > 0.0 ? Colour { p.over } : fg, align);
        } else {
            const double v = i == BarM ? snap.momentary : snap.shortTerm;
            const bool above = std::isfinite(v) && v > s.loudnessTarget;
            drawInBox(canvas, formatLufs(v), toUi(L.readout[i]), readoutFont, above ? Colour { p.warn } : fg, align);
        }
    }

    // Figures
    const bool measured = std::isfinite(snap.integrated);
    const std::string integrated = formatLufs(snap.integrated);
    const std::string lra = measured ? ui::numberText(snap.range, 1) : kNoValue;
    const std::string plr = measured && snap.truePeakMaxDb > -99 ? ui::numberText(snap.truePeakMaxDb - snap.integrated, 1) : kNoValue;
    const std::string peak = formatSigned(snap.truePeakMaxDb);
    const char *peakUnit = s.truePeak ? "dBTP" : "dBFS";
    const Colour peakColor = snap.truePeakMaxDb > 0.0 ? Colour { p.over } : fg;
    if (L.figures == Figures::Full) {
        drawFigure(canvas, toUi(L.integrated), "INTEGRATED", integrated, "LUFS", fg,
                   std::floor((L.integrated.h - 12.0 * t) * 0.8), s);
        const double gridSize = std::floor(15.0 * t);
        drawFigure(canvas, toUi(L.grid[0]), "LRA", lra, "LU", fg, gridSize, s);
        drawFigure(canvas, toUi(L.grid[1]), s.truePeak ? "TP MAX" : "PK MAX", peak, peakUnit, peakColor, gridSize, s);
        drawFigure(canvas, toUi(L.grid[2]), "PLR", plr, "LU", fg, gridSize, s);
        if (!L.elapsed.empty()) {
            drawInBox(canvas, formatElapsed(snap.measuredSeconds), toUi(L.elapsed), numberFont(12 * t, Weight::Regular),
                      { p.text, 0.78 }, Align::Right);
        }
        if (!L.reset.empty()) drawResetButton(canvas, toUi(L.reset), p);
    } else if (L.figures == Figures::Compact) {
        const Rect st = toUi(L.stats);
        const double rowH = L.m.statsRow;
        const char *peakLabel = s.truePeak ? "TP" : "PK";
        if (L.statsTwoColumns) {
            const double colW = std::floor((st.w - 8.0) / 2.0);
            const Rect left { st.x, st.y, colW, rowH }, right { st.x + colW + 8.0, st.y, colW, rowH };
            drawStatCell(canvas, left, "I", integrated, "LUFS", fg, s);
            drawStatCell(canvas, right, "LRA", lra, "LU", fg, s);
            drawStatCell(canvas, left.offset(0, rowH + 1), peakLabel, peak, peakUnit, peakColor, s);
            drawStatCell(canvas, right.offset(0, rowH + 1), "PLR", plr, "LU", fg, s);
        } else {
            const Rect row { st.x, st.y, st.w, rowH };
            drawStatCell(canvas, row, "I", integrated, "LUFS", fg, s);
            drawStatCell(canvas, row.offset(0, rowH + 1), peakLabel, peak, peakUnit, peakColor, s);
        }
    }

    // Stereo
    if (!L.correlation.empty()) {
        drawStereoRow(canvas, toUi(L.correlation), snap.correlation, snap.stereoSilent && snap.channels != 1, false, s);
    }
    if (!L.balance.empty()) drawStereoRow(canvas, toUi(L.balance), snap.balanceDb, snap.stereoSilent, true, s);
    if (!L.psr.empty()) drawPsrRow(canvas, toUi(L.psr), snap, s);
    if (!L.history.empty()) {
        const Rect plot = toUi(L.historyPlot);
        drawHistoryTrace(canvas, plot, snap, s);
        const Rect name { L.history.x, L.history.y, L.history.w, L.m.historyName };
        if (!_mouseX || !drawHistoryValue(canvas, name, plot, *_mouseX, snap.history, s)) {
            drawIfFits(canvas, { labelRun("LAST 60 S", t, { p.text, 0.6 }) }, name, Align::Left);
        }
    }
}

// --- Analog ---

namespace {

struct FaceColors {
    uint32_t faceCentre, faceEdge;   // backlight gradient
    uint32_t ink;                    // scale, numbers
    uint32_t red;                    // +0..+3 zone
    uint32_t needle[2];              // per channel (second used on a shared face)
    uint32_t bezel;
    uint32_t pivot;
    double glass;                    // glare strength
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
            const auto mix = [](uint32_t a, uint32_t b, double t) {
                const auto ch = [&](int sh) {
                    return static_cast<uint32_t>(std::lround(((a >> sh) & 0xFF) * (1 - t) + ((b >> sh) & 0xFF) * t)) << sh;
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

// Angle from straight up, clockwise.
Point polar(Point pivot, double radius, double degrees) {
    const double a = degrees * kPi / 180.0;
    return { pivot.x + radius * std::sin(a), pivot.y - radius * std::cos(a) };
}

void strokeArc(Canvas &canvas, Point pivot, double radius, double fromDeg, double toDeg, double width, Colour c) {
    const int steps = std::max(8, static_cast<int>(std::fabs(toDeg - fromDeg)));
    canvas.moveTo(polar(pivot, radius, fromDeg));
    for (int i = 1; i <= steps; ++i) canvas.lineTo(polar(pivot, radius, fromDeg + (toDeg - fromDeg) * i / steps));
    canvas.stroke({ c, width });
}

// Where everything on one face goes. All three passes work from the same
// numbers, so the layers they draw line up exactly.
struct FaceGeometry {
    bool tooSmall = true;          // nothing is drawn in such a cell
    Rect face, inner;              // bezel outline, window inside it
    double corner = 0, H = 0, Wd = 0, line = 0;
    double R = 0, half = 0, zeroDeg = 0;   // scale radius, half sweep, 0 VU angle
    Point pivot;
    Point ledCentre;
    double ledR = 0;
};

FaceGeometry faceGeometry(const Rect &cell) {
    FaceGeometry g;
    // A classic face is about 1.55 : 1.
    const double aspect = 1.55;
    double w = cell.w, h = w / aspect;
    if (h > cell.h) { h = cell.h; w = h * aspect; }
    if (w < 40 || h < 26) return g;
    g.tooSmall = false;
    g.face = { std::round(cell.midX() - w / 2), std::round(cell.midY() - h / 2), std::round(w), std::round(h) };
    g.corner = std::max(3.0, w * 0.035);
    const double bezelW = std::max(1.5, w * 0.012);
    g.inner = g.face.inset(bezelW, bezelW);
    g.H = g.inner.h;
    g.Wd = g.inner.w;
    // Radius chosen so the outer numbers at both ends stay on the face.
    g.R = std::min(0.80 * g.H, 0.52 * g.Wd);
    g.pivot = { g.inner.midX(), g.inner.y + 0.30 * g.H + g.R };
    g.half = vu_face::kSweepDegrees / 2.0;
    g.zeroDeg = vu_face::angle(0.0);
    g.line = std::max(1.0, g.H * 0.008);
    g.ledR = std::max(2.5, g.H * 0.035);
    g.ledCentre = { g.inner.maxX() - g.Wd * 0.08, g.inner.y + g.H * 0.13 };
    return g;
}

// Clip to the window inside the bezel, within the caller's Scope.
void clipToWindow(Canvas &canvas, const FaceGeometry &g) {
    canvas.addRoundedRect(g.inner, g.corner * 0.8);
    canvas.clip();
}

// Everything under the needles that only changes with the settings or the
// size: bezel, backlight, scales, legend and captions.
void drawFaceStatic(Canvas &canvas, const FaceGeometry &g, const FaceColors &fc, const DisplaySettings &s,
                    const int *channels, int needleCount, const std::string &caption) {
    const Rect inner = g.inner;
    const double H = g.H, Wd = g.Wd, line = g.line;
    const double R = g.R, half = g.half, zeroDeg = g.zeroDeg;
    const Point pivot = g.pivot;
    const Canvas::Scope scope(canvas);

    // Bezel and face
    canvas.addRoundedRect(g.face, g.corner);
    canvas.fill({ fc.bezel });
    clipToWindow(canvas, g);

    // Backlight: brightest low in the middle, falling off to the edges.
    canvas.radialGradient({ inner.midX(), inner.y + inner.h * 0.78 }, inner.w * 0.72, { fc.faceCentre }, { fc.faceEdge });

    // Scale arc, red zone above 0 VU
    strokeArc(canvas, pivot, R, -half, zeroDeg, line, { fc.ink });
    strokeArc(canvas, pivot, R + H * 0.022, zeroDeg, half, H * 0.04, { fc.red });
    strokeArc(canvas, pivot, R, zeroDeg, half, line, { fc.red });

    // Tick marks and numbers
    const auto tick = [&](double from, double to, double deg, double width, Colour c) {
        canvas.moveTo(polar(pivot, from, deg));
        canvas.lineTo(polar(pivot, to, deg));
        canvas.stroke({ c, width });
    };
    const Font numFont { std::max(7.0, H * 0.085), Weight::Medium };
    for (double vu : vu_face::majorMarks()) {
        const double deg = vu_face::angle(vu);
        const Colour ink { vu > 0 ? fc.red : fc.ink };
        tick(R, R + H * 0.075, deg, line * 1.4, ink);
        const Point t = polar(pivot, R + H * 0.15, deg);
        drawInBox(canvas, std::to_string(static_cast<int>(std::fabs(vu))),
                  { t.x - H * 0.12, t.y - H * 0.06, H * 0.24, H * 0.12 }, numFont, ink);
    }
    for (double vu : vu_face::minorMarks()) {
        tick(R, R + H * 0.045, vu_face::angle(vu), line, { vu > 0 ? fc.red : fc.ink });
    }
    // Signs just inside the ends of the scale
    const Font signFont { std::max(7.0, H * 0.09), Weight::Medium };
    const Point minus = polar(pivot, R - H * 0.14, -half + 3.0), plus = polar(pivot, R - H * 0.12, half - 3.0);
    drawInBox(canvas, "−", { minus.x - H * 0.08, minus.y - H * 0.07, H * 0.16, H * 0.14 }, signFont, { fc.ink });
    drawInBox(canvas, "+", { plus.x - H * 0.08, plus.y - H * 0.07, H * 0.16, H * 0.14 }, signFont, { fc.red });

    // Percentage scale inside the arc (100% = 0 VU)
    const Font pctFont { std::max(6.0, H * 0.052) };
    const double pctR = R - H * 0.03;
    strokeArc(canvas, pivot, pctR, vu_face::angle(-60.0), zeroDeg, line * 0.7, { fc.ink, 0.6 });
    for (int pct = 0; pct <= 100; pct += 20) {
        const double deg = -half + vu_face::percentFraction(pct) * vu_face::kSweepDegrees;
        tick(pctR, pctR - H * 0.035, deg, line * 0.8, { fc.ink, 0.75 });
        if (pct > 0) {
            const Point t = polar(pivot, pctR - H * 0.085, deg);
            drawInBox(canvas, std::to_string(pct), { t.x - H * 0.09, t.y - H * 0.04, H * 0.18, H * 0.08 }, pctFont,
                      { fc.ink, 0.75 });
        }
    }

    // Legend
    drawInBox(canvas, s.needle == NeedleBallistics::VU ? "VU" : "PPM", { inner.x, inner.y + H * 0.56, Wd, H * 0.2 },
              { std::max(9.0, H * 0.17) }, { fc.ink, 0.9 });
    if (!caption.empty()) {
        // On a shared face each channel letter takes its needle's colour.
        const Font capFont { std::max(7.0, H * 0.075), Weight::Semibold };
        const Rect capBox { inner.x + Wd * 0.05, inner.y + H * 0.80, Wd * 0.25, H * 0.12 };
        if (needleCount > 1) {
            static constexpr const char *kLetters[2] = { "L", "R" };
            std::vector<ui::TextRun> runs;
            for (int i = 0; i < needleCount; ++i) {
                runs.push_back({ std::string(i ? "  " : "") + kLetters[channels[i]], capFont, { fc.needle[i] } });
            }
            canvas.drawText(runs, placeInBox(Canvas::textSize(runs), capBox, Align::Left));
        } else {
            drawInBox(canvas, caption, capBox, capFont, { fc.ink, 0.7 }, Align::Left);
        }
    }
    // The reference with a plain hyphen, as the faces have always had it.
    char reference[32];
    std::snprintf(reference, sizeof reference, "0 = %d dBFS", static_cast<int>(std::lround(s.referenceDbfs)));
    drawInBox(canvas, reference, { inner.x + Wd * 0.62, inner.y + H * 0.82, Wd * 0.34, H * 0.1 },
              { std::max(6.0, H * 0.05) }, { fc.ink, 0.55 }, Align::Right);
}

// What moves: the peak LED and the needles. The LED is drawn whole here,
// label included: a lit dot's glow over a static label would cover it, and a
// lit dot over an unlit one would leave a dark fringe.
void drawFaceLive(Canvas &canvas, const FaceGeometry &g, const FaceColors &fc, const DisplaySettings &s,
                  const Snapshot &snap, const int *channels, int needleCount) {
    const double H = g.H;
    const Canvas::Scope scope(canvas);
    clipToWindow(canvas, g);

    // Peak LED (any of this face's channels over the threshold)
    if (s.peakLed) {
        bool lit = false;
        for (int i = 0; i < needleCount; ++i) lit = lit || snap.ch[channels[i]].peakDb > s.peakLedDbfs;
        const double r = g.ledR;
        const Point c = g.ledCentre;
        const Rect dot { c.x - r, c.y - r, 2 * r, 2 * r };
        if (lit) {
            const Canvas::Scope glow(canvas);
            canvas.setShadow({ 0, 0, r * 3.0, { 0xFFFF3B20 } });
            fillRounded(canvas, dot, r, { 0xFFFF4A2E });
        } else {
            fillRounded(canvas, dot, r, { 0xFF5A1C14 });
        }
        drawInBox(canvas, "PEAK", { c.x - H * 0.1, c.y + r + 1, H * 0.2, H * 0.06 },
                  { std::max(5.0, H * 0.042), Weight::Semibold }, { fc.ink, 0.6 });
    }

    // Needles, drawn last needle first so channel 0 sits on top
    const Canvas::Scope shadowed(canvas);
    canvas.setShadow({ H * 0.012, H * 0.018, H * 0.012, { 0xFF000000, 0.35 } });
    for (int i = needleCount - 1; i >= 0; --i) {
        const double deg = vu_face::angle(snap.ch[channels[i]].needleDb);
        canvas.moveTo(polar(g.pivot, g.R * 0.32, deg));
        canvas.lineTo(polar(g.pivot, g.R + H * 0.10, deg));
        canvas.stroke({ { fc.needle[needleCount > 1 ? i : 0] }, std::max(1.0, H * 0.011), ui::Cap::Round });
    }
}

// What sits over the needles: pivot housing, glass glare, window shadow.
void drawFaceOverlay(Canvas &canvas, const FaceGeometry &g, const FaceColors &fc) {
    const Rect inner = g.inner;
    const double H = g.H;
    const Canvas::Scope scope(canvas);
    clipToWindow(canvas, g);

    // Pivot housing across the bottom edge
    const double pr = H * 0.20;
    const Point c { inner.midX(), inner.maxY() + pr * 0.35 };
    canvas.fillEllipse({ c.x - pr * 1.25, c.y - pr, pr * 2.5, pr * 2 }, { fc.pivot });

    // Glass glare over the upper half
    if (fc.glass > 0) {
        canvas.linearGradient({ inner.x, inner.y }, { inner.x, inner.y + H * 0.5 }, { 0xFFFFFFFF, fc.glass },
                              { 0xFFFFFFFF, 0.0 });
    }

    // Inner shadow along the edge of the window, thrown by a ring round it
    canvas.setShadow({ 0, H * 0.02, H * 0.04, { 0xFF000000, 0.45 } });
    canvas.addRoundedRect(inner.inset(-H * 0.02, -H * 0.02), g.corner);
    canvas.stroke({ { 0xFF000000 }, H * 0.04 });
}

} // namespace

void MeterPicture::drawAnalog(Canvas &canvas, const DisplaySettings &s, const Snapshot &snap, Pass pass) {
    const Rect area = Rect { 0, 0, _size.w, _size.h }.inset(4, 4);
    const FaceColors fc = faceColors(s);
    const auto drawFace = [&](const Rect &cell, const int *channels, int needleCount, const char *caption) {
        const FaceGeometry g = faceGeometry(cell);
        if (g.tooSmall) return;
        if (pass == Pass::Static) drawFaceStatic(canvas, g, fc, s, channels, needleCount, caption);
        if (pass == Pass::Live) drawFaceLive(canvas, g, fc, s, snap, channels, needleCount);
        if (pass == Pass::Overlay) drawFaceOverlay(canvas, g, fc);
    };
    static constexpr int kBoth[2] = { 0, 1 };
    static constexpr const int *kLeft = &kBoth[0], *kRight = &kBoth[1];

    const bool mono = snap.channels == 1;
    if (mono || s.needleLayout == NeedleLayout::Single) {
        drawFace(area, kBoth, mono ? 1 : 2, mono ? "MONO" : "LR");
        return;
    }
    // Two faces: side by side or stacked, whichever gives the bigger face.
    const double aspect = 1.55;
    const auto faceArea = [&](double cw, double ch) {
        double w = cw, h = w / aspect;
        if (h > ch) { h = ch; w = h * aspect; }
        return w * h;
    };
    const double gap = 6.0;
    const double halfW = (area.w - gap) / 2, halfH = (area.h - gap) / 2;
    if (faceArea(halfW, area.h) >= faceArea(area.w, halfH)) {
        drawFace({ area.x, area.y, halfW, area.h }, kLeft, 1, "L");
        drawFace({ area.x + halfW + gap, area.y, halfW, area.h }, kRight, 1, "R");
    } else {
        drawFace({ area.x, area.y, area.w, halfH }, kLeft, 1, "L");
        drawFace({ area.x, area.y + halfH + gap, area.w, halfH }, kRight, 1, "R");
    }
}

} // namespace kathos::meter
