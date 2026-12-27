//
//  SpectrumLevels.cpp
//  kathos-render (ported from foo_jl_spectrum_mac SpectrumView.mm)
//

#include "kathos/render/SpectrumLevels.h"

#include "kathos/render/ColourMix.h"

#include <algorithm>
#include <cmath>
#include <optional>

namespace kathos::spectrum {

using ui::Canvas;
using ui::Colour;
using ui::Point;
using ui::Rect;
using ui::SpectrumTrace;
using ui::withAlpha;

namespace {

constexpr double kShadowAlpha = 0.35;
constexpr double kSideLineWidth = 1.5;
constexpr double kPeakCapHeight = 2.0;

// Bars with LED segments: a segment every kLedPitch along the magnitude
// axis, kLedGap of it dark; unlit segments at this alpha of the bar color.
constexpr double kLedPitch = 4.0;
constexpr double kLedGap = 1.0;
constexpr double kLedUnlitAlpha = 0.08;
// The afterglow of a segment the level has left (LED segments): starts at
// this fraction of full brightness and is gone after the Afterglow time.
constexpr double kLedGlowStart = 0.34;

// --- The curve ---

// Curve knots sit at band centres ((i + 0.5) / n) so they line up with the
// frequency grid. The first and last bands are held flat out to the plot
// edges (0 and 1) so the curve spans the full width instead of stopping
// half a band short at each end. Knots are in (frequency, magnitude) space;
// SpectrumPlot::at() is affine, so Bezier control points map through it
// unchanged.
std::vector<Point> knotsOf(const std::vector<float>& values) {
    std::vector<Point> k;
    if (values.empty()) return k;
    const auto level = [&](size_t i) { return static_cast<double>(std::clamp(values[i], 0.0f, 1.0f)); };
    const size_t n = values.size();
    k.reserve(n + 2);
    k.push_back({0.0, level(0)});
    for (size_t i = 0; i < n; ++i) k.push_back({(static_cast<double>(i) + 0.5) / static_cast<double>(n), level(i)});
    k.push_back({1.0, level(n - 1)});
    return k;
}

// Slopes of the smooth curve through the knots: Steffen's monotone cubic
// tangents. The curve never overshoots past neighbouring knots, so peaks stay
// where the data puts them and the curve cannot leave the 0..1 magnitude
// range.
std::vector<double> tangentsOf(const std::vector<Point>& k) {
    const size_t n = k.size();
    if (n < 2) return std::vector<double>(n, 0.0);
    std::vector<double> tangent(n, 0.0), slope(n - 1);
    for (size_t i = 0; i + 1 < n; ++i) {
        const double h = k[i + 1].x - k[i].x;
        slope[i] = h > 0 ? (k[i + 1].y - k[i].y) / h : 0.0;
    }
    tangent[0] = slope[0];
    tangent[n - 1] = slope[n - 2];
    for (size_t i = 1; i + 1 < n; ++i) {
        const double s0 = slope[i - 1], s1 = slope[i];
        if (s0 * s1 <= 0) continue;  // local extremum or flat: zero tangent
        const double h0 = k[i].x - k[i - 1].x, h1 = k[i + 1].x - k[i].x;
        const double pm = (s0 * h1 + s1 * h0) / (h0 + h1);
        const double lim = std::min({std::fabs(s0), std::fabs(s1), 0.5 * std::fabs(pm)});
        tangent[i] = (s0 > 0 ? 2.0 : -2.0) * lim;
    }
    return tangent;
}

// The curve lies flat between two knots on the floor. A line leaves those
// spans out: it meets the floor and stops instead of tracing the plot's
// bottom edge where (or while) there is no signal.
bool spanOnFloor(Point a, Point b) {
    constexpr double kFloor = 0.001;
    return a.y <= kFloor && b.y <= kFloor;
}

// Level (0..1 of the dB window) to stripe strength (0..1): the square of
// the level, as on MiniMeters. Loud bands stand out, and mid-level ones (most
// of a mix above the bass) still show; a steeper curve leaves only the bass.
double stripeStrength(double level) {
    if (level <= 0.0) return 0.0;
    const double x = std::min(1.0, level);
    return x * x;
}

// The slow shadow behind: the level's colour greyed down.
Colour shadowColour(const Colour& level) { return ui::mix(level, 0.6, ui::mix(ui::kBlack, 0.5, ui::kWhite)); }

// Side-channel line: the bar colour's complementary hue, so it reads as a
// separate signal in every theme.
Colour sideColour(const Colour& level) {
    const ui::Hsb c = ui::hsbOf(level);
    return ui::colourOf({c.h + 0.5, std::max(c.s, 0.55), std::max(c.b, 0.75)});
}

} // namespace

// --- The two ways to draw ---

class SpectrumLevels::Shapes {
public:
    virtual ~Shapes() = default;

    // Rectangles that do not overlap; the colour runs along the magnitude axis.
    virtual void fillRects(const std::vector<Rect>& rects, const Colour& bottom, const Colour& top) = 0;
    void fillRects(const std::vector<Rect>& rects, const Colour& colour) { fillRects(rects, colour, colour); }
    virtual void strokeCurve(const std::vector<float>& values, double width, const Colour& colour) = 0;
    // The area under the curve, from `bottom` at the floor to `top` at the
    // curve's highest point.
    virtual void fillUnderCurve(const std::vector<float>& values, const Colour& bottom, const Colour& top) = 0;
    // One stripe per band over the full magnitude range, or up to the curve:
    // the louder the band, the more opaque, up to `strongest` (0..1), so
    // dominant frequencies stand out. Neighbouring bands blend smoothly.
    virtual void drawStripes(const std::vector<float>& values, double strongest, const Colour& colour, bool underCurve) = 0;
    // Show the rectangles between the two calls through stripes across the
    // magnitude axis: `lit` of every `pitch` points.
    virtual void beginLed(double pitch, double lit) = 0;
    virtual void endLed() = 0;
};

namespace {

class TraceShapes final : public SpectrumLevels::Shapes {
public:
    explicit TraceShapes(SpectrumTrace& trace) : _trace(trace) {}

    void fillRects(const std::vector<Rect>& rects, const Colour& bottom, const Colour& top) override {
        if (!rects.empty()) _trace.addRects(rects, bottom, top);
    }
    void strokeCurve(const std::vector<float>& values, double width, const Colour& colour) override {
        _trace.addLine(addCurve(values), width, colour);
    }
    void fillUnderCurve(const std::vector<float>& values, const Colour& bottom, const Colour& top) override {
        const float highest = values.empty() ? 0.0f : *std::max_element(values.begin(), values.end());
        _trace.addArea(addCurve(values), bottom, top, std::clamp(highest, 0.0f, 1.0f));
    }
    void drawStripes(const std::vector<float>& values, double strongest, const Colour& colour, bool underCurve) override {
        const int under = underCurve ? addCurve(values) : -1;
        const double n = static_cast<double>(values.size());
        _samples.resize(static_cast<size_t>(_trace.sampleCount()));
        for (size_t s = 0; s < _samples.size(); ++s) {
            // Between the two nearest band centres.
            const double x = std::clamp(_trace.sampleFraction(static_cast<int>(s)) * n - 0.5, 0.0, n - 1);
            const size_t i = static_cast<size_t>(x), j = std::min(i + 1, values.size() - 1);
            const double u = x - static_cast<double>(i);
            _samples[s] = static_cast<float>(strongest * (stripeStrength(values[i]) * (1.0 - u) + stripeStrength(values[j]) * u));
        }
        _trace.addStripes(_samples, under, colour);
    }
    void beginLed(double pitch, double lit) override { _trace.setLedStripes(pitch, lit); }
    void endLed() override { _trace.setLedStripes(0, 0); }

private:
    // The curve through `values` at each of the trace's samples, spans on the
    // floor marked as having no line. Returns its index.
    int addCurve(const std::vector<float>& values) {
        sample(values);
        return _trace.addCurve(_samples);
    }

    void sample(const std::vector<float>& values) {
        const int count = _trace.sampleCount();
        _samples.assign(static_cast<size_t>(count), SpectrumTrace::kNoLine);
        const std::vector<Point> k = knotsOf(values);
        if (k.size() < 2) return;
        const std::vector<double> tangent = tangentsOf(k);
        size_t i = 0;   // the span the sample is in
        for (int s = 0; s < count; ++s) {
            const double x = std::clamp(_trace.sampleFraction(s), 0.0, 1.0);
            while (i + 2 < k.size() && x > k[i + 1].x) ++i;
            const Point a = k[i], b = k[i + 1];
            const double h = b.x - a.x;
            const double t = h > 0 ? (x - a.x) / h : 0.0;
            if (spanOnFloor(a, b) && t > 0.0 && t < 1.0) continue;
            const double t2 = t * t, t3 = t2 * t;
            _samples[static_cast<size_t>(s)] =
                static_cast<float>((2 * t3 - 3 * t2 + 1) * a.y + (t3 - 2 * t2 + t) * h * tangent[i] +
                                   (3 * t2 - 2 * t3) * b.y + (t3 - t2) * h * tangent[i + 1]);
        }
        // The sample nearest to a knot takes its level, so a narrow peak that
        // falls between two samples keeps its height.
        const double first = _trace.sampleFraction(0), span = _trace.sampleFraction(count - 1) - first;
        if (span <= 0.0) return;
        for (const Point& p : k) {
            const long s = std::lround((p.x - first) / span * (count - 1));
            if (s < 0 || s >= count) continue;
            float& at = _samples[static_cast<size_t>(s)];
            if (at > SpectrumTrace::kNoLine) at = static_cast<float>(p.y);
        }
    }

    SpectrumTrace& _trace;
    std::vector<float> _samples;   // a curve or stripes, reused
};

class CanvasShapes final : public SpectrumLevels::Shapes {
public:
    CanvasShapes(Canvas& canvas, const SpectrumPlot& plot) : _canvas(canvas), _plot(plot) {}

    void fillRects(const std::vector<Rect>& rects, const Colour& bottom, const Colour& top) override {
        if (bottom == top) {
            _canvas.fillRects(rects.data(), rects.size(), bottom);
            return;
        }
        for (const Rect& r : rects) {
            const Canvas::Scope scope(_canvas);
            _canvas.clip(r);
            _canvas.linearGradient({r.x, r.y}, _plot.vertical ? Point{r.maxX(), r.y} : Point{r.x, r.maxY()}, bottom, top);
        }
    }
    void strokeCurve(const std::vector<float>& values, double width, const Colour& colour) override {
        const std::vector<Point> k = knotsOf(values);
        if (k.empty()) return;
        _canvas.moveTo(_plot.at(k[0].x, k[0].y));
        addCurve(k, true);
        _canvas.stroke({colour, width, ui::Cap::Butt, ui::Join::Round});
    }
    void fillUnderCurve(const std::vector<float>& values, const Colour& bottom, const Colour& top) override {
        const std::vector<Point> k = knotsOf(values);
        if (k.empty()) return;
        addArea(k);
        if (bottom == top) {
            _canvas.fill(bottom);
            return;
        }
        const Canvas::Scope scope(_canvas);
        _canvas.clip();
        const auto highest = std::max_element(k.begin(), k.end(), [](Point a, Point b) { return a.y < b.y; });
        _canvas.linearGradient(_plot.at(0.0, 0.0), _plot.at(0.0, highest->y), bottom, top);
    }
    void drawStripes(const std::vector<float>& values, double strongest, const Colour& colour, bool underCurve) override {
        std::vector<ui::GradientStop> stops(values.size());
        for (size_t i = 0; i < values.size(); ++i) {
            stops[i] = {(static_cast<double>(i) + 0.5) / static_cast<double>(values.size()),
                        withAlpha(colour, strongest * stripeStrength(values[i]))};
        }
        const Canvas::Scope scope(_canvas);
        if (underCurve) {
            addArea(knotsOf(values));
            _canvas.clip();
        }
        _canvas.clip(_plot.rect());
        _canvas.linearGradient(_plot.at(0.0, 0.0), _plot.at(1.0, 0.0), stops);
    }
    void beginLed(double pitch, double lit) override {
        std::vector<Rect> stripes;
        for (double from = 0; from < _plot.mag; from += pitch) {
            stripes.push_back(_plot.box(0, _plot.freq, from, std::min(lit, _plot.mag - from)));
        }
        _led.emplace(_canvas);
        _canvas.clip(stripes.data(), stripes.size());
    }
    void endLed() override { _led.reset(); }

private:
    // Append the smooth curve through the knots to the path, whose current
    // point is already at the first.
    void addCurve(const std::vector<Point>& k, bool liftAtFloor) {
        const std::vector<double> tangent = tangentsOf(k);
        bool lifted = false;
        for (size_t i = 0; i + 1 < k.size(); ++i) {
            const Point a = k[i], b = k[i + 1];
            if (liftAtFloor && spanOnFloor(a, b)) {
                lifted = true;
                continue;
            }
            if (lifted) _canvas.moveTo(_plot.at(a.x, a.y));
            lifted = false;
            const double third = (b.x - a.x) / 3.0;
            _canvas.curveTo(_plot.at(a.x + third, a.y + tangent[i] * third),
                            _plot.at(b.x - third, b.y - tangent[i + 1] * third), _plot.at(b.x, b.y));
        }
    }
    void addArea(const std::vector<Point>& k) {
        _canvas.moveTo(_plot.at(0.0, 0.0));
        _canvas.lineTo(_plot.at(k[0].x, k[0].y));
        addCurve(k, false);
        _canvas.lineTo(_plot.at(1.0, 0.0));
        _canvas.closePath();
    }

    Canvas& _canvas;
    const SpectrumPlot& _plot;
    std::optional<Canvas::Scope> _led;
};

} // namespace

// --- What is drawn ---

void SpectrumLevels::draw(Canvas& canvas, const Frame& frame) {
    CanvasShapes shapes(canvas, frame.plot);
    draw(shapes, frame);
}

void SpectrumLevels::draw(SpectrumTrace& trace, const Frame& frame) {
    TraceShapes shapes(trace);
    draw(shapes, frame);
}

void SpectrumLevels::draw(Shapes& shapes, const Frame& frame) {
    const SpectrumValues& v = frame.values;
    const SpectrumSettings& s = frame.settings;
    if (s.drawMode == DrawModeBars) {
        drawBars(shapes, frame);
        return;
    }
    const bool stripes = s.curveStyle == CurveStyleColorBars || s.curveStyle == CurveStyleLineColorBars;
    const bool line = s.curveStyle != CurveStyleColorBars;

    // Shadow area behind, then the fill, then the instantaneous curve and peak line.
    if (s.shadowFill && !stripes) {
        const Colour shade = withAlpha(shadowColour(frame.colour), kShadowAlpha);
        shapes.fillUnderCurve(v.shadow, shade, shade);
    }
    if (stripes) {
        // In the theme's own colour: one colour per theme. With a line the
        // stripes only fill the area under it.
        shapes.drawStripes(v.bars, s.colorBarBrightness / 100.0, frame.colour, line);
    } else if (s.curveStyle == CurveStyleFilled) {
        shapes.fillUnderCurve(v.bars, withAlpha(frame.colour, 0.10), withAlpha(frame.colour, 0.65));
    }
    if (!v.side.empty() && v.side.size() == v.bars.size()) shapes.strokeCurve(v.side, kSideLineWidth, sideColour(frame.colour));
    if (!line) return;

    // Peak hold first, thin and faded, so the live curve on top is the one
    // the eye follows.
    if (s.peakHold) shapes.strokeCurve(v.peaks, kPeakLineWidth, withAlpha(frame.colour, kPeakLineAlpha));
    shapes.strokeCurve(v.bars, kLiveLineWidth, frame.colour);
}

// Each layer is drawn for all bars before the next (bars never overlap),
// and single-colour layers go out as one fill. With an "Auto" bar
// count there can be ~1000 bars per frame.
void SpectrumLevels::drawBars(Shapes& shapes, const Frame& frame) {
    const SpectrumPlot& plot = frame.plot;
    const SpectrumValues& v = frame.values;
    const SpectrumSettings& s = frame.settings;
    const Colour& base = frame.colour;
    const size_t n = v.bars.size();
    const double slot = plot.freq / static_cast<double>(n);
    const double gap = std::max(0.0, std::min(slot * (s.gapPercent / 100.0), slot - 1.0));

    // Snap bar edges to device pixels. With narrow slots (e.g. "Auto" at
    // 2pt/bar) a fractional gap is antialiased into two faint pixels or
    // vanishes depending on its sub-pixel phase, so neighbouring bars look
    // fused in a repeating pattern. Any non-zero gap is at least 1px wide.
    const double scale = frame.scale;
    const auto snap = [&](double x) { return std::round(x * scale) / scale; };
    const double px = 1.0 / scale;
    double gapSnapped = snap(gap);
    if (s.gapPercent > 0 && gapSnapped < px) gapSnapped = px;
    const double gapLead = std::floor(gapSnapped * scale / 2.0) / scale;

    struct Span { double from, length; };
    std::vector<Span> spans(n);
    for (size_t i = 0; i < n; ++i) {
        const double a = snap(static_cast<double>(i) * slot), b = snap(static_cast<double>(i + 1) * slot);
        spans[i] = {a + gapLead, (b - a) - gapSnapped};
        if (spans[i].length < px) spans[i] = {a, std::max(px, b - a)};  // too narrow for a gap
    }
    // Bar i from the floor up to `level`.
    const auto bar = [&](size_t i, double level) { return plot.box(spans[i].from, spans[i].length, 0, level * plot.mag); };

    // LED segments: the bars and their shadow are drawn through stripes
    // across the magnitude axis, light whole segments only, and the unlit
    // segments glow faintly up to the top, as on a hardware analyzer.
    const bool led = s.ledSegments && plot.mag >= 2.0 * kLedPitch;
    const double pitch = std::max(2.0 * px, snap(kLedPitch));
    const auto shown = [&](float level) {
        const double c = std::clamp(static_cast<double>(level), 0.0, 1.0);
        if (!led || c <= 0) return c;
        return std::min(1.0, std::ceil(c * plot.mag / pitch - 0.05) * pitch / plot.mag);
    };
    std::vector<double> levels(n);
    std::transform(v.bars.begin(), v.bars.end(), levels.begin(), shown);

    std::vector<Rect> rects;   // one colour's bars
    rects.reserve(n);
    if (led) {
        shapes.beginLed(pitch, pitch - std::max(px, snap(kLedGap)));
        for (size_t i = 0; i < n; ++i) rects.push_back(bar(i, 1.0));
        shapes.fillRects(rects, withAlpha(base, kLedUnlitAlpha));
    }
    // With LED segments the shadow is an afterglow instead.
    _glowing = false;
    if (led && s.ledGlowMs > 0) {
        drawAfterglow(shapes, frame, pitch, rects, levels);
    } else if (s.shadowFill && !led) {
        for (size_t i = 0; i < n; ++i) {
            const double shadow = shown(v.shadow[i]);
            if (shadow > levels[i] + 0.005) rects.push_back(bar(i, shadow));
        }
        shapes.fillRects(rects, shadowColour(base));
    }

    rects.clear();
    if (s.barStyle == BarStyleSpectrum) {
        const double brightness = frame.dark ? 1.0 : 0.9;
        for (size_t i = 0; i < n; ++i) {
            if (levels[i] * plot.mag < 1.0) continue;
            const double hue = 0.66 - 0.75 * static_cast<double>(i) / static_cast<double>(std::max<size_t>(1, n - 1));
            rects.assign(1, bar(i, levels[i]));
            shapes.fillRects(rects, ui::colourOf({std::max(0.0, hue), 0.85, brightness}));
        }
    } else {
        for (size_t i = 0; i < n; ++i) {
            if (levels[i] * plot.mag >= 1.0) rects.push_back(bar(i, levels[i]));
        }
        if (s.barStyle == BarStyleGradient) {
            shapes.fillRects(rects, ui::mix(base, 0.55, ui::kBlack), ui::mix(base, 0.25, ui::kWhite));
        } else {
            shapes.fillRects(rects, base);
        }
    }
    if (led) shapes.endLed();

    if (!v.side.empty() && v.side.size() == n) shapes.strokeCurve(v.side, kSideLineWidth, sideColour(base));

    if (s.peakHold) {
        rects.clear();
        for (size_t i = 0; i < n; ++i) {
            const double peak = shown(v.peaks[i]);
            if (peak > 0.001) rects.push_back(plot.box(spans[i].from, spans[i].length, peak * plot.mag, kPeakCapHeight));
        }
        shapes.fillRects(rects, frame.dark ? ui::mix(base, 0.7, ui::kWhite) : ui::mix(base, 0.5, ui::kBlack));
    }
}

// A segment the level has just left glows at kLedGlowStart of full brightness
// and fades out over the Afterglow time, so a falling level trails off like a
// phosphor. `slots`: each bar at full height; `levels`: how much of it is lit.
void SpectrumLevels::drawAfterglow(Shapes& shapes, const Frame& frame, double pitch, const std::vector<Rect>& slots,
                                   const std::vector<double>& levels) {
    const SpectrumPlot& plot = frame.plot;
    const double seconds = frame.settings.ledGlowMs / 1000.0;
    const size_t bars = levels.size(), segments = static_cast<size_t>(std::ceil(plot.mag / pitch));
    if (_litBars != bars || _litSegments != segments) {
        _litAt.assign(bars * segments, -1e9);
        _litBars = bars;
        _litSegments = segments;
    }
    // The glow goes out in kGlowLevels steps: each step's segments
    // (neighbours in a bar merged into one rect) are filled at once.
    // A fill per segment, each through the stripe clip, cost more to
    // render than everything else in the frame together.
    for (auto& step : _glowRects) step.clear();
    for (size_t i = 0; i < bars; ++i) {
        const size_t lit = std::min(segments, static_cast<size_t>(std::lround(levels[i] * plot.mag / pitch)));
        double* row = _litAt.data() + i * segments;
        std::fill(row, row + lit, frame.now);
        int runLevel = -1;
        size_t runStart = 0;
        const auto flush = [&](size_t end) {
            if (runLevel < 0) return;
            const double from = static_cast<double>(runStart) * pitch, size = static_cast<double>(end - runStart) * pitch;
            const Rect& s = slots[i];
            _glowRects[static_cast<size_t>(runLevel)].push_back(plot.vertical ? Rect{plot.x + from, s.y, size, s.h}
                                                                              : Rect{s.x, plot.y + from, s.w, size});
        };
        for (size_t k = lit; k < segments; ++k) {
            const double age = frame.now - row[k];
            int level = -1;
            if (age < seconds) {
                _glowing = true;
                level = std::min(kGlowLevels - 1, static_cast<int>((1.0 - age / seconds) * kGlowLevels));
            }
            if (level != runLevel) {
                flush(k);
                runLevel = level;
                runStart = k;
            }
        }
        flush(segments);
    }
    for (int level = 0; level < kGlowLevels; ++level) {
        const double glow = kLedGlowStart * (level + 1) / kGlowLevels;
        shapes.fillRects(_glowRects[static_cast<size_t>(level)],
                         withAlpha(frame.colour, kLedUnlitAlpha + (1.0 - kLedUnlitAlpha) * glow));
    }
}

} // namespace kathos::spectrum
