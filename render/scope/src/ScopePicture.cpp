//
//  ScopePicture.cpp
//  kathos-render (ported from foo_jl_vectorscope_mac VectorscopeView.mm)
//

#include "kathos/render/ScopePicture.h"

#include "kathos/render/TextBox.h"

#include <algorithm>
#include <cmath>

namespace kathos::scope {

namespace {

using ui::Canvas;
using ui::Colour;
using ui::Font;
using ui::Point;
using ui::Rect;
using ui::Size;
using ui::withAlpha;

// Bars ease to new readings over this long.
constexpr double kBarEase = 0.08;
// A held end of the recent range closes in on the bar over this long.
constexpr double kRangeRelease = 0.25;
constexpr double kRangeAlpha = 0.35;
// Scopes smaller than this skip the quarter-scale guide.
constexpr double kMinQuarterRingRadius = 80.0;

Rect toUi(const scope_layout::Rect& r) { return {r.x, r.y, r.w, r.h}; }

bool bandMeter(const ScopeSettings& s) { return s.correlationMode == CorrelationBands; }

Font labelFont(const ScopeSettings& s) { return {static_cast<double>(s.textSize), ui::Weight::Regular, true}; }

Colour labelColour(const ScopePicture& p) {
    // Labels track opacity directly so 0% hides the grid entirely. A gentle
    // boost keeps them a touch more legible than the lines at low settings.
    return withAlpha(p.colours.grid, std::min(1.0, p.settings.gridOpacity / 100.0 * 1.4));
}

// Goniometer: the diamond is full scale at gain 1, the vertical axis mid
// (L+R), the horizontal side (L-R), the diagonals left-only and right-only.
// Lissajous is the same picture turned 45 degrees: a square with left along
// x, right along y, and mid and side on the diagonals.
void drawGrid(Canvas& canvas, const ScopePicture& picture) {
    const Rect plot = toUi(picture.layout.plot);
    const double cx = plot.midX(), cy = plot.midY(), r = plot.w / 2.0;
    const bool square = picture.settings.style == ScopeStyleLissajous;

    // The full-scale outline shrunk to `scale`.
    const auto addOutline = [&](double scale) {
        const double s = std::round(r * scale);
        if (square) {
            // Half a pixel in, so the one-pixel stroke stays sharp.
            const Rect o = Rect{cx - s, cy - s, 2.0 * s, 2.0 * s}.inset(0.5, 0.5);
            canvas.moveTo({o.x, o.y});
            canvas.lineTo({o.maxX(), o.y});
            canvas.lineTo({o.maxX(), o.maxY()});
            canvas.lineTo({o.x, o.maxY()});
        } else {
            canvas.moveTo({cx, cy + s});
            canvas.lineTo({cx + s, cy});
            canvas.lineTo({cx, cy - s});
            canvas.lineTo({cx - s, cy});
        }
        canvas.closePath();
    };
    const auto addLine = [&](Point from, Point to) {
        canvas.moveTo(from);
        canvas.lineTo(to);
    };

    ui::Stroke stroke{withAlpha(picture.colours.grid, picture.settings.gridOpacity / 100.0)};
    addOutline(1.0);
    // Upright axes
    addLine({cx + 0.5, cy - r}, {cx + 0.5, cy + r});
    addLine({cx - r, cy + 0.5}, {cx + r, cy + 0.5});
    // Diagonal axes, out to the outline
    const double d = square ? r : r / 2;
    addLine({cx - d, cy + d}, {cx + d, cy - d});
    addLine({cx + d, cy + d}, {cx - d, cy - d});
    canvas.stroke(stroke);

    // Half scale (-6 dB) and, where there is room, quarter scale (-12 dB), dashed
    stroke.dash = 2.0;
    stroke.gap = 3.0;
    addOutline(0.5);
    if (r >= kMinQuarterRingRadius) addOutline(0.25);
    canvas.stroke(stroke);
}

void drawAxisLabels(Canvas& canvas, const ScopePicture& picture) {
    const Font font = labelFont(picture.settings);
    const Rect plot = toUi(picture.layout.plot);
    const double cx = plot.midX(), cy = plot.midY(), r = plot.w / 2.0;
    const auto draw = [&](const char* text, double x, double y) {
        const Size size = Canvas::textSize(text, font);
        canvas.drawText(text, {x - size.w / 2, y - size.h / 2}, font, labelColour(picture));
    };
    const double off = picture.layout.metrics.labelInset / 2.0;
    if (picture.settings.style == ScopeStyleLissajous) {
        // Just outside the square, at the positive end of each axis: L on
        // the right, R on top, M and S off the upper corners.
        draw("L", cx + r + off, cy);
        draw("R", cx, cy + r + off);
        draw("M", cx + r + off, cy + r + off);
        draw("S", cx - r - off, cy + r + off);
    } else {
        // Just outside the diamond: M above the top corner, S beside the side
        // corners, L / R off the middle of the upper edges.
        draw("M", cx, cy + r + off);
        draw("S", cx - r - off, cy);
        draw("S", cx + r + off, cy);
        draw("L", cx - r / 2 - off, cy + r / 2 + off);
        draw("R", cx + r / 2 + off, cy + r / 2 + off);
    }
}

// The still part of the correlation meter, under the bars: their tracks and
// names, and the scale.
void drawBarScale(Canvas& canvas, const ScopePicture& picture) {
    using namespace scope_layout;
    const Result& L = picture.layout;
    if (L.bars == 0) return;
    const bool labels = picture.settings.showLabels;
    const Font font = labelFont(picture.settings);
    const Colour colour = labelColour(picture);

    static constexpr const char* kBandNames[kBandCount] = {"Lo", "Mid", "Hi"};
    for (int i = 0; i < L.bars; ++i) {
        const ui::Rect t = toUi(L.track[i]), line = toUi(L.legend[i]);
        canvas.fillRect(t, withAlpha(picture.colours.grid, 0.30));
        if (!labels || !bandMeter(picture.settings)) continue;
        const Size size = Canvas::textSize(kBandNames[i], font);
        const Point at = L.vertical ? Point{line.x, line.midY() - size.h / 2}
                                    : Point{t.x - L.metrics.rowLabelWidth, t.midY() - size.h / 2};
        canvas.drawText(kBandNames[i], at, font, colour);
    }
    if (!labels) return;

    const Size lo = Canvas::textSize("-1", font), zero = Canvas::textSize("0", font), hi = Canvas::textSize("+1", font);
    const ui::Rect t = toUi(L.track[L.bars - 1]);
    if (L.vertical) {
        // Right-aligned in a column on the outer edge of the strip.
        const double right = L.position == MeterLeft ? L.meter.x + kMeterPad + L.metrics.scaleWidth - 4.0
                                                     : L.meter.x + L.meter.w - kMeterPad;
        canvas.drawText("+1", {right - hi.w, t.maxY() - hi.h}, font, colour);
        canvas.drawText("0", {right - zero.w, std::round(t.midY()) - zero.h / 2}, font, colour);
        canvas.drawText("-1", {right - lo.w, t.y}, font, colour);
    } else {
        const double y = t.y - kBarGap / 2.0 - L.metrics.scaleHeight + 1.0;
        canvas.drawText("-1", {t.x, y}, font, colour);
        canvas.drawText("0", {std::round(t.midX()) - zero.w / 2, y}, font, colour);
        canvas.drawText("+1", {t.maxX() - hi.w, y}, font, colour);
    }
}

} // namespace

scope_layout::Result layoutFor(Size size, const ScopeSettings& settings) {
    scope_layout::Input in;
    in.width = size.w;
    in.height = size.h;
    in.position = settings.meterPosition;
    in.showMeter = settings.showCorrelation;
    in.bars = bandMeter(settings) ? kBandCount : 1;
    in.barThickness = settings.barThickness;
    in.labels = settings.showLabels;
    in.textScale = settings.textSize / 9.0;
    return scope_layout::layout(in);
}

void drawStill(Canvas& canvas, Size size, const ScopePicture& picture) {
    canvas.fillRect({0, 0, size.w, size.h}, {picture.colours.background});
    if (!picture.layout.plot.empty()) {
        if (picture.settings.showGrid) drawGrid(canvas, picture);
        if (picture.layout.axisLabels) drawAxisLabels(canvas, picture);
    }
    if (!picture.layout.meter.empty()) drawBarScale(canvas, picture);
}

// --- The bars ---

void CorrelationBars::configure(const ScopeSettings& settings) {
    for (Row& row : _rows) row.range.configure(settings.rangeHoldMs / 1000.0, kRangeRelease);
}

void CorrelationBars::setTarget(int row, float value, bool silent) {
    _rows[row].targetSilent = silent;
    _rows[row].target = silent ? 0.0f : std::clamp(value, -1.0f, 1.0f);
}

bool CorrelationBars::advance(double dt) {
    const float k = static_cast<float>(1.0 - std::exp(-std::max(dt, 0.0) / kBarEase));
    bool changed = false;
    for (Row& row : _rows) {
        float next = row.shown + (row.target - row.shown) * k;
        if (std::fabs(row.target - next) < 0.002f) next = row.target;
        // A silent row keeps its bar until it has eased back to the centre.
        const bool silent = row.targetSilent && next == 0.0f;
        if (next != row.shown || silent != row.shownSilent) changed = true;
        row.shown = next;
        row.shownSilent = silent;

        // The range starts afresh when a row comes back from silence.
        const float low = row.range.low(), high = row.range.high();
        if (silent) row.range.reset(0.0f);
        else row.range.update(next, dt);
        if (row.range.low() != low || row.range.high() != high) changed = true;
    }
    return changed;
}

void CorrelationBars::reset() {
    for (Row& row : _rows) {
        row.target = row.shown = 0.0f;
        row.targetSilent = row.shownSilent = true;
        row.range.reset(0.0f);
    }
}

Size CorrelationBars::textSize(const std::string& text, const Font& font) {
    if (font.size != _sizesFor) {
        _sizes.clear();
        _sizesFor = font.size;
    }
    const auto known = _sizes.find(text);
    if (known != _sizes.end()) return known->second;
    return _sizes.emplace(text, Canvas::textSize(text, font)).first->second;
}

void CorrelationBars::draw(Canvas& canvas, const ScopePicture& picture, uint32_t negative) {
    const scope_layout::Result& L = picture.layout;
    const ScopeSettings& s = picture.settings;
    const bool vertical = L.vertical, bands = bandMeter(s);
    const Font font = labelFont(s);
    // Band bars take the band colours of a band-coloured trace, so the meter
    // doubles as its legend.
    const bool bandColours = bands && s.traceColorMode == TraceColorBands;

    for (int i = 0; i < L.bars; ++i) {
        const Row& row = _rows[i];
        const Rect t = toUi(L.track[i]);
        // Along the bar -1 is at `lo` and +1 at `hi`; `across` is its other axis.
        const double lo = vertical ? t.y : t.x;
        const double hi = lo + (vertical ? t.h : t.w);
        const double mid = std::round((lo + hi) / 2.0), half = (hi - lo) / 2.0;
        const double across = vertical ? t.x : t.y, thickness = vertical ? t.w : t.h;
        // Fill the bar from `from` on, widened by `grow` on both sides.
        const auto fill = [&](double from, double length, double grow, Colour colour) {
            canvas.fillRect(vertical ? Rect{across - grow, from, thickness + 2.0 * grow, length}
                                     : Rect{from, across - grow, length, thickness + 2.0 * grow}, colour);
        };

        if (!row.shownSilent) {
            const double p = mid + row.shown * half;
            const uint32_t positive = bandColours ? picture.colours.bands[i] : picture.colours.trace;
            if (s.rangeHoldMs > 0) {
                // Recent range, dim behind the bar: where the reading has just been.
                const double from = mid + row.range.low() * half, to = mid + row.range.high() * half;
                if (from < mid) fill(from, std::min(to, mid) - from, 0.0, withAlpha(negative, kRangeAlpha));
                if (to > mid) fill(std::max(from, mid), to - std::max(from, mid), 0.0, withAlpha(positive, kRangeAlpha));
            }
            const Colour colour{row.shown >= 0 ? positive : negative};
            fill(std::min(mid, p), std::fabs(p - mid), 0.0, colour);
            // Cursor stays visible when the reading sits at the centre.
            fill(std::max(lo, std::min(hi - 2.0, p - 1.0)), 2.0, 1.0, colour);
        }
        fill(mid - 0.5, 1.0, 1.0, withAlpha(picture.colours.grid, 0.9));

        if (!s.showLabels) continue;
        // With a hyphen, as on the scale.
        const std::string readout = row.shownSilent ? "--"
                                                    : (std::signbit(row.shown) ? "-" : "+") + ui::numberText(std::fabs(row.shown), 2);
        const Size size = textSize(readout, font);
        const Rect line = toUi(L.legend[i]);
        Point at{t.maxX() + L.metrics.readoutWidth - size.w, t.midY() - size.h / 2};
        if (vertical) at = {bands ? line.maxX() - size.w : line.midX() - size.w / 2, line.midY() - size.h / 2};
        canvas.drawText(readout, at, font, labelColour(picture));
    }
}

} // namespace kathos::scope
