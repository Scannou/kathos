//
//  MeterLayout.cpp
//  kathos-core (ported from foo_jl_levelmeter_mac)
//

#include "kathos/meter/MeterLayout.h"
#include <algorithm>
#include <cmath>

namespace kathos::meter_layout {

namespace {

const double kGroupGap = 12.0;      // level group to loudness group
const double kPairGap = 3.0;        // between MOM and ST
const double kMinBarsLength = 60.0;
const double kMinFullBars = 120.0;  // vertical: bars keep this much before the large figures shrink
const double kMinHorizontalBars = 80.0;
const double kMinFiguresShare = 0.85;   // horizontal: the figures column can be dragged this much narrower
const double kSideGap = 17.0;       // horizontal: clip pips to the figures column
const double kLoudRatio = 0.82;     // horizontal: loudness bar height to level bar height
const double kHeaderGap = 3.0;      // header to the first row
const double kPipWidth = 7.0;       // horizontal clip pip
const double kFigureGap = 10.0;     // between the blocks of the large figures
const double kStereoGap = 8.0;      // between the stereo rows of the large figures
const double kCornerRoom = 6.0;     // extra bottom margin: the window's resize grip sits in the corner
const double kHistoryRowGap = 3.0;  // between BAL, PSR and the trace
const double kHistoryMinWidth = 120.0;
const double kHistoryMinHeight = 38.0;     // with its name: less shows no shape
const double kHistoryMaxHeight = 62.0; // horizontal; a vertical panel's trace takes what the divider gives it
const double kIntegratedWidth = 132.0;    // the large number with its unit, when the trace is beside it
const double kHistoryBesideMinWidth = 80.0;

// Height of the compact figures: two rows of four.
double compactStatsHeight(const Metrics &m) { return 2 * m.statsRow + 4.0; }

double figuresHeight(const Metrics &m, Figures f, int stereoRows) {
    switch (f) {
        case Figures::Full:
            return m.integratedHeight + kFigureGap + m.gridHeight +
                   (stereoRows > 0 ? kFigureGap + stereoRows * m.stereoRow + (stereoRows - 1) * kStereoGap : 0.0);
        case Figures::Compact:
            return compactStatsHeight(m) + stereoRows * (m.stereoRow + 3.0);
        default:
            return stereoRows > 0 ? stereoRows * (m.stereoRow + 3.0) - 3.0 : 0.0;
    }
}

// Lay the figures out from (x, y), `w` wide. `h` above their own height is
// spread between the blocks of the large form.
void placeFigures(Result &r, Figures f, bool correlation, bool balance, bool elapsed, double x, double y, double w, double h) {
    const Metrics &m = r.m;
    const int rows = (int)correlation + (int)balance;
    const double need = figuresHeight(m, f, rows);
    r.figures = f;
    if (f == Figures::Full) {
        const int gaps = rows > 0 ? 2 : 1;
        const double extra = std::max(0.0, h - need) / gaps;
        const double gap = std::min(kFigureGap + extra, kFigureGap * 3.0);
        r.integrated = { x, y, w, m.integratedHeight };
        if (elapsed) {
            const double button = std::round(22.0 * m.text);
            r.reset = { x + w - button, y + m.integratedHeight - button - 4.0, button, button };
            const double elapsedW = 40.0 * m.text;
            r.elapsed = { r.reset.x - 6.0 - elapsedW, r.reset.y, elapsedW, button };
            r.integrated.w = r.elapsed.x - 4.0 - x;
        }
        double yy = y + m.integratedHeight + gap;
        const double cellGap = 10.0;
        const double cellW = std::floor((w - 2 * cellGap) / 3.0);
        for (int i = 0; i < 3; ++i) r.grid[i] = { x + i * (cellW + cellGap), yy, cellW, m.gridHeight };
        r.stats = { x, y, w, yy + m.gridHeight - y };
        yy += m.gridHeight + gap;
        if (correlation) { r.correlation = { x, yy, w, m.stereoRow }; yy += m.stereoRow + kStereoGap; }
        if (balance) r.balance = { x, yy, w, m.stereoRow };
        return;
    }
    double yy = y;
    if (f == Figures::Compact) {
        r.stats = { x, yy, w, compactStatsHeight(m) - 2.0 };
        r.statsTwoColumns = w >= 150.0 * m.text;
        yy += compactStatsHeight(m);
    }
    if (correlation) { r.correlation = { x, yy, w, m.stereoRow }; yy += m.stereoRow + 3.0; }
    if (balance) r.balance = { x, yy, w, m.stereoRow };
}

void setHistory(Result &r, const Rect &area) {
    const double name = r.m.historyName + 2.0;
    r.history = area;
    r.historyPlot = { area.x, area.y + name, area.w, area.h - name };
}

// PSR and the history use only space left below the existing figures. They
// never participate in the degradation order or move an existing part.
void placeHistory(Result &r, bool trace, double x, double w, double bottom, double maxHeight) {
    if (r.figures == Figures::None) return;
    const Rect *anchor = !r.balance.empty() ? &r.balance
                          : !r.correlation.empty() ? &r.correlation
                          : !r.stats.empty() ? &r.stats : nullptr;
    if (!anchor) return;

    const double psrY = anchor->maxY() + kHistoryRowGap;
    if (psrY + r.m.stereoRow > bottom + 0.5) return;
    r.psr = { x, psrY, w, r.m.stereoRow };
    if (!trace) return;

    const double traceY = r.psr.maxY() + kHistoryRowGap;
    const double available = bottom - traceY;
    if (w < kHistoryMinWidth || available < kHistoryMinHeight) return;
    setHistory(r, { x, traceY, w, std::min(maxHeight, available) });
}

// The trace to the right of the large integrated number, as high as it with its
// name.
void placeHistoryBeside(Result &r) {
    if (r.figures != Figures::Full) return;
    const double numberW = kIntegratedWidth * r.m.text;
    const Rect i = r.integrated;
    const Rect beside { i.x + numberW, i.y, i.w - numberW, i.h - 4.0 };
    // Under the figures already, and higher there: it stays.
    if (beside.w < kHistoryBesideMinWidth || beside.h < r.history.h) return;
    setHistory(r, beside);
    r.integrated.w = numberW - 8.0;
}

Result vertical(const Input &in) {
    Result r;
    r.vertical = true;
    r.m = Metrics::forText(in.text);
    const Metrics &m = r.m;
    const double W = in.width - 2 * kPad, H = in.height - 2 * kPad - kCornerRoom;
    if (W <= 0 || H <= 0) return r;

    bool readouts = in.readouts, headers = true, loudBars = in.loudness;
    bool correlation = in.correlation, balance = in.balance;
    Figures fig = in.loudness ? (!in.compact && W >= 200.0 * m.text ? Figures::Full : Figures::Compact) : Figures::None;
    bool names = true;   // last resort: the names under the bars and the pips go
    auto pipH = [&] { return names ? kPipShort + 4.0 : 0.0; };
    auto labelH = [&] { return names ? m.labelSize + 3.0 : 0.0; };
    double dragged = 0.0;
    auto figuresH = [&] {
        if (dragged > 0) return 12.0 + dragged;
        const int rows = (int)correlation + (int)balance;
        if (fig == Figures::None && rows == 0) return 0.0;
        return 12.0 + figuresHeight(m, fig, rows);   // divider and its gap
    };
    auto barsLength = [&] {
        return H - (headers ? m.headerHeight + 4.0 : 0.0) - (readouts ? m.readoutHeight + 2.0 : 0.0) - pipH() -
               labelH() - figuresH();
    };
    // Short panels give up the extras before the bars get too short.
    if (fig == Figures::Full && barsLength() < kMinFullBars) fig = Figures::Compact;
    if (barsLength() < kMinBarsLength) headers = false;
    if (barsLength() < kMinBarsLength) balance = false;
    if (barsLength() < kMinBarsLength) correlation = false;
    if (barsLength() < kMinBarsLength) fig = Figures::None;
    if (barsLength() < kMinBarsLength) readouts = false;
    if (barsLength() < 4.0) names = false;
    // As high as the user made them, once it is settled what is shown: the bars
    // give the room, PSR and the trace come into it.
    if (fig != Figures::None) {
        const double natural = figuresHeight(m, fig, (int)correlation + (int)balance);
        const double least = fig == Figures::Full ? kMinFullBars : kMinBarsLength;
        r.minFiguresSize = natural;
        r.maxFiguresSize = std::max(natural, std::floor(natural + barsLength() - least));
        dragged = in.figuresHeight > 0 ? std::clamp(in.figuresHeight, r.minFiguresSize, r.maxFiguresSize) : natural;
        r.figuresSize = dragged;
    }
    const double barsH = std::max(1.0, barsLength());

    // Bar widths: all four equal, capped so wide panels don't get slabs.
    double barW = 0.0;
    auto fit = [&] {
        if (loudBars) {
            const double fixed = 2 * m.scaleWidth + kGroupGap + kPairGap;
            barW = std::min(kMaxBarWidth, (W - fixed) / 4.0);
        } else {
            barW = std::min(kMaxBarWidth, (W - m.scaleWidth) / 2.0);
        }
    };
    fit();
    if (loudBars && barW < 6.0) { loudBars = false; fit(); }
    barW = std::floor(std::max(barW, 1.0));

    const double contentW = loudBars ? 4 * barW + 2 * m.scaleWidth + kGroupGap + kPairGap
                                     : 2 * barW + m.scaleWidth;
    const double x0 = std::round(kPad + (W - contentW) / 2.0);
    double xs[BarCount];
    xs[BarL] = x0;
    xs[BarR] = x0 + barW + m.scaleWidth;
    xs[BarM] = xs[BarR] + barW + kGroupGap;
    xs[BarS] = xs[BarM] + barW + kPairGap;

    double y = kPad;
    if (headers) {
        r.header[0] = { xs[BarL] - 4.0, y, xs[BarR] + barW - xs[BarL] + 8.0, m.headerHeight };
        if (loudBars) r.header[1] = { xs[BarM] - 4.0, y, xs[BarS] + barW + m.scaleWidth - xs[BarM] + 8.0, m.headerHeight };
        y += m.headerHeight + 4.0;
    }
    const double readoutY = y;
    if (readouts) y += m.readoutHeight + 2.0;
    const double pipY = y;
    y += pipH();
    const double barsY = y;
    y += barsH;
    const double labelY = y + 3.0;
    y += labelH();

    const int bars = loudBars ? 4 : 2;
    for (int i = 0; i < bars; ++i) {
        r.bar[i] = { xs[i], barsY, barW, barsH };
        if (names) {
            r.label[i] = { xs[i] - (i >= BarM ? kPairGap / 2.0 : 4.0), labelY,
                           barW + (i >= BarM ? kPairGap : 8.0), m.labelSize };
        }
        // Loudness numbers have only the narrow pair gap to spill into.
        if (readouts && (i <= BarR || barW >= 26.0 * m.text)) {
            // Numbers may be wider than a thin bar: let them spill into the gaps.
            // MOM and ST: no spill, so neighbouring numbers shrink rather than touch.
            const double spill = i == BarM || i == BarS ? 0.0 : 6.0;
            r.readout[i] = { xs[i] - spill, readoutY, barW + 2 * spill, m.readoutHeight };
        }
    }
    for (int c = 0; c < 2 && names; ++c) {
        const double pw = std::min(barW, 22.0);
        r.clip[c] = { xs[c] + (barW - pw) / 2.0, pipY + 1.0, pw, kPipShort - 1.0 };
    }
    r.scale = { xs[BarL] + barW, barsY, m.scaleWidth, barsH };
    if (names) r.scaleUnit[0] = { r.scale.x, labelY, r.scale.w, m.labelSize };
    if (loudBars) {
        r.loudnessScale = { xs[BarS] + barW, barsY, m.scaleWidth, barsH };
        if (names) r.scaleUnit[1] = { r.loudnessScale.x, labelY, r.loudnessScale.w, m.labelSize };
    }

    if (figuresH() > 0) {
        r.divider = { kPad, std::round(y + 5.0), W, 1.0 };
        y += 12.0;
        // The figures at their own height: what is above it goes to PSR and the trace.
        placeFigures(r, fig, correlation, balance, in.elapsed, kPad, y, W, 0.0);
        if (in.loudness) placeHistory(r, in.history, kPad, W, kPad + H, H);
        if (in.history) placeHistoryBeside(r);
    }
    return r;
}

Result horizontal(const Input &in) {
    Result r;
    r.vertical = false;
    r.m = Metrics::forText(in.text);
    Metrics &m = r.m;
    const double W = in.width - 2 * kPad, H = in.height - 2 * kPad - kCornerRoom;
    if (W <= 0 || H <= 0) return r;

    bool readouts = in.readouts, loudBars = in.loudness;
    bool correlation = in.correlation, balance = in.balance;
    Figures fig = !in.loudness ? Figures::None : in.compact ? Figures::Compact : Figures::Full;
    double labelW = in.loudness ? m.rowLabelWidth : 14.0 * m.text;
    const double pipCol = 4.0 + kPipWidth;

    // The figures column on the right.
    double dragged = 0.0;
    auto sideW = [&] {
        if (dragged > 0) return dragged;
        if (fig == Figures::Full) return m.fullWidth;
        return fig == Figures::Compact || correlation || balance ? m.statsWidth : 0.0;
    };
    auto sideH = [&] { return figuresHeight(m, fig, (int)correlation + (int)balance); };
    auto barsLength = [&] {
        const double side = sideW();
        return W - labelW - (readouts ? m.readoutWidth + 4.0 : 0.0) - pipCol - (side > 0 ? side + kSideGap : 0.0);
    };
    if (fig == Figures::Full && (sideH() > H + 0.5 || barsLength() < kMinHorizontalBars * 2.5)) fig = Figures::Compact;
    if (sideH() > H + 0.5) balance = false;
    if (sideH() > H + 0.5) correlation = false;
    if (sideH() > H + 0.5) fig = Figures::None;
    if (sideW() > 0 && barsLength() < kMinHorizontalBars * 2) {
        fig = Figures::None;
        correlation = balance = false;
    }
    if (barsLength() < kMinHorizontalBars) readouts = false;
    if (barsLength() < 20.0) labelW = 0.0;   // last resort: the names go
    // As wide as the user made it, once it is settled what is shown: dragging
    // moves the divider and nothing comes or goes.
    if (sideW() > 0) {
        const double natural = sideW();
        const double least = kMinHorizontalBars * (fig == Figures::Full ? 2.5 : 2.0);
        r.minFiguresSize = std::ceil(natural * kMinFiguresShare);
        r.maxFiguresSize = std::max(natural, std::floor(natural + barsLength() - least));
        dragged = in.figuresWidth > 0 ? std::clamp(in.figuresWidth, r.minFiguresSize, r.maxFiguresSize) : natural;
        r.figuresSize = dragged;
    }
    const double barsW = std::max(1.0, barsLength());
    const bool side = sideW() > 0;

    // Rows from the top: [header] L, scale, R, gap, [header] MOM, ST, [LUFS scale].
    bool headers = true, lufsScale = loudBars;
    auto fixed = [&] {
        double f = m.scaleHeight + 4.0;
        if (headers) f += m.headerHeight + kHeaderGap;
        if (loudBars) {
            f += kGroupGap + kPairGap;
            if (headers) f += m.headerHeight + kHeaderGap;
            if (lufsScale) f += m.scaleHeight + 2.0;
        }
        return f;
    };
    double hl = 0.0;
    auto fit = [&] {
        const double share = loudBars ? 2.0 + 2.0 * kLoudRatio : 2.0;
        hl = std::min(kMaxBarHeight, (H - fixed()) / share);
    };
    fit();
    auto loudReadoutsFit = [&] {
        const double level = std::floor(std::max(hl, 1.0));
        const double loud = loudBars ? std::max(1.0, std::floor(level * kLoudRatio)) : 0.0;
        return !loudBars || loud + kPairGap >= m.readoutHeight - 2.0;
    };
    // Short panels: drop the headers, then the LUFS scale, then tighten the
    // level scale (ticks may then touch the numbers) before the bars get thin.
    if (hl < 12.0 && headers) { headers = false; fit(); }
    // Compact panels give up the LUFS scale before dropping MOM and ST numbers.
    if (fig == Figures::Compact && readouts && loudBars && !loudReadoutsFit() && lufsScale) {
        lufsScale = false; fit();
    }
    if (hl < 9.0 && lufsScale) { lufsScale = false; fit(); }
    if (hl < 9.0) { m.scaleHeight = 12.0 * m.text; fit(); }
    // The shortest compact panels tighten the level scale once more rather
    // than losing the loudness numbers.
    if (fig == Figures::Compact && readouts && loudBars && !loudReadoutsFit() && m.scaleHeight > 12.0) {
        m.scaleHeight = 12.0; fit();
    }
    if (loudBars && hl < 4.0) { loudBars = false; lufsScale = false; fit(); }
    hl = std::floor(std::max(hl, 1.0));
    const double hm = loudBars ? std::max(1.0, std::floor(hl * kLoudRatio)) : 0.0;
    // A number is taller than a thin bar: MOM and ST keep theirs only when
    // they clear each other. NOW must stay with those numbers.
    const bool loudReadouts = hm + kPairGap >= m.readoutHeight - 2.0;
    const double blockH = fixed() + 2 * hl + 2 * hm;

    // Bars and figures share a top edge; the pair is centred in the panel.
    const double groupH = std::max(blockH, side ? sideH() : 0.0);
    const double y0 = std::round(kPad + (H - groupH) / 2.0);
    const double barsX = kPad + labelW;
    const double numX = barsX + barsW + 4.0;
    const double pipX = barsX + barsW + (readouts ? m.readoutWidth + 4.0 : 0.0) + 4.0;

    double ys[BarCount] = { 0, 0, 0, 0 };
    const double hs[BarCount] = { hl, hl, hm, hm };
    double y = y0;
    if (headers) {
        r.header[0] = { barsX, y, barsW, m.headerHeight };
        if (readouts) r.columnHeader[0] = { numX, y, m.readoutWidth, m.headerHeight };
        y += m.headerHeight + kHeaderGap;
    }
    ys[BarL] = y;
    y += hl + 2.0;
    r.scale = { barsX, y, barsW, m.scaleHeight };
    y += m.scaleHeight + 2.0;
    ys[BarR] = y;
    y += hl;
    if (loudBars) {
        y += kGroupGap;
        if (headers) {
            r.header[1] = { barsX, y, barsW, m.headerHeight };
            if (readouts && loudReadouts) r.columnHeader[1] = { numX, y, m.readoutWidth, m.headerHeight };
            y += m.headerHeight + kHeaderGap;
        }
        ys[BarM] = y;
        y += hm + kPairGap;
        ys[BarS] = y;
        y += hm;
        if (lufsScale) r.loudnessScale = { barsX, y + 2.0, barsW, m.scaleHeight };
    }
    const int bars = loudBars ? 4 : 2;
    for (int i = 0; i < bars; ++i) {
        r.bar[i] = { barsX, ys[i], barsW, hs[i] };
        // Text centred on its bar, but kept inside the panel when the
        // bar is thinner than the text.
        auto centred = [&](double h) { return std::max(0.0, std::min(in.height - h, ys[i] + hs[i] / 2.0 - h / 2.0)); };
        // MOM and ST sit close: their names shrink with the rows.
        const double labelH = i >= BarM ? std::min(m.labelSize, hm + kPairGap) : m.labelSize;
        if (labelW > 0) r.label[i] = { kPad, centred(labelH), labelW - 4.0, labelH };
        if (readouts && (i <= BarR || loudReadouts)) {
            r.readout[i] = { numX, centred(m.readoutHeight), m.readoutWidth, m.readoutHeight };
        }
    }
    for (int c = 0; c < 2; ++c) {
        const double ph = std::min(hl, kPipLong * m.text);
        r.clip[c] = { pipX, ys[c] + (hl - ph) / 2.0, kPipWidth, ph };
    }

    if (side) {
        const double sx = kPad + W - sideW();
        r.divider = { std::round(sx - kSideGap / 2.0), y0, 1.0, groupH };
        placeFigures(r, fig, correlation, balance, in.elapsed, sx, y0, sideW(), groupH);
        if (in.history) placeHistoryBeside(r);
        if (in.loudness) {
            const bool trace = in.history && r.history.empty();
            // Small by choice: the trace goes on to where the bars end, as high as
            // that makes it, or below them where that is too little.
            if (in.compact) placeHistory(r, trace, sx, sideW(), y0 + groupH, H);
            if (r.psr.empty() || (trace && r.history.empty())) placeHistory(r, trace, sx, sideW(), kPad + H, kHistoryMaxHeight);
        }
    }
    return r;
}

} // namespace

Result layout(const Input &in) {
    bool vert;
    switch (in.orientation) {
        case meter::Orientation::Vertical:   vert = true; break;
        case meter::Orientation::Horizontal: vert = false; break;
        default:
            // Bars run along the longer side; square-ish panels stay upright.
            vert = in.height * 1.4 >= in.width;
            break;
    }
    return vert ? vertical(in) : horizontal(in);
}

} // namespace kathos::meter_layout
