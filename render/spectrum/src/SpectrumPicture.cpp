//
//  SpectrumPicture.cpp
//  kathos-render (ported from foo_jl_spectrum_mac SpectrumView.mm)
//

#include "kathos/render/SpectrumPicture.h"

#include "kathos/render/ColourMix.h"
#include "kathos/render/CornerTag.h"

#include <kathos/core/AutoTop.h>
#include <kathos/pitch/Notes.h>
#include <kathos/spectrum/BandMap.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <limits>

namespace kathos::spectrum {

using ui::Canvas;
using ui::Colour;
using ui::Font;
using ui::Point;
using ui::Rect;
using ui::Size;
using ui::Weight;
using ui::withAlpha;

namespace {

// What the margins below are given for.
constexpr double kLabelFontSize = 11.0;
// The magnitude axis needs a wide margin for "-80" labels; the frequency
// axis a thinner one. Which screen edge holds which depends on orientation.
// Beside a horizontal plot the dB column widens to its widest label.
constexpr double kDbThick = 42.0;    // along the magnitude axis
constexpr double kDbLabelGap = 6.0;  // plot edge to dB label
constexpr double kFreqThick = 22.0;  // along the frequency axis
// Empty border on the right and at the bottom (the background still fills
// it), where labels keep clear of the window edge. The plot runs to the left
// and top edges.
constexpr double kMarginRight = 4.0;
constexpr double kMarginBottom = 10.0;

// A vertical plot with no dB labels below it runs to the bottom edge too, so
// its frequency scale lines up with a Kathos Spectrogram beside it.
double marginBottom(bool vertical, bool dbLabels) { return vertical && !dbLabels ? 0.0 : kMarginBottom; }

// Frequency gridlines at these fractions of the grid opacity: the decades
// (100 Hz, 1 kHz, 10 kHz) stand out without glaring, the lines between them
// recede further. dB lines take the full opacity.
constexpr double kDecadeGridAlpha = 0.7;
constexpr double kMinorGridAlpha = 0.45;
// Labels are the background pushed this far to white or black; at the decades
// further, so those are easy to find.
constexpr double kLabelStrength = 0.62;
constexpr double kDecadeLabelStrength = 0.92;

// The readout's level hold: how long a level stays, and how fast it then falls.
constexpr double kReadoutHoldSeconds = 0.5;
constexpr double kReadoutFallDbPerSec = 12.0;

// `value` as printf's `format` for one double has it, whatever the C locale.
std::string printed(const char* format, double value) {
    char text[64];
    std::snprintf(text, sizeof text, format, value);
    std::string s(text);
    std::replace(s.begin(), s.end(), ',', '.');
    return s;
}

// Compact 3-significant-digit frequency in the style of hardware analyzers:
// 21.5, 147, 1k14, 12k5, 20k.
std::string compactHz(double f) {
    if (f <= 0) return "0";
    const int digits = static_cast<int>(std::floor(std::log10(f))) + 1;
    const double scale = std::pow(10.0, 3 - digits);
    f = std::round(f * scale) / scale;

    const bool kilo = f >= 1000.0;
    const double v = kilo ? f / 1000.0 : f;
    std::string s = printed(v >= 100 ? "%.0f" : v >= 10 ? "%.1f" : "%.2f", v);
    const size_t point = s.find('.');
    if (point != std::string::npos) {
        s.erase(s.find_last_not_of('0') + 1);
        if (s.size() == point + 1) s.pop_back();
    }
    if (!kilo) return s;
    if (point < s.size()) s[point] = 'k';
    else s += 'k';
    return s;
}

// Exact frequency for the readout; finer than the axis labels.
std::string readoutHz(double f) {
    if (f >= 10000.0) return printed("%.1f kHz", f / 1000.0);
    if (f >= 1000.0) return printed("%.2f kHz", f / 1000.0);
    return printed("%.0f Hz", f);
}

// Nearest equal-tempered note (A4 = 440 Hz) and the offset from it in cents.
std::string noteAndCents(double f) {
    if (f <= 0) return {};
    const pitch::NearestNote n = pitch::nearestNote(f);
    const long cents = std::lround(n.cents);
    return pitch::noteNameText(n.note) + (cents < 0 ? " " : " +") + std::to_string(cents) + "¢";
}

// How many times its power of ten a frequency is.
double mantissaOf(double f) { return f / std::pow(10.0, std::floor(std::log10(f) + 1e-9)); }
bool isAbout(double value, double wanted) { return std::fabs(value - wanted) < 1e-6; }

void line(Canvas& canvas, Point from, Point to, const ui::Stroke& stroke) {
    canvas.moveTo(from);
    canvas.lineTo(to);
    canvas.stroke(stroke);
}

} // namespace

// --- What it shows ---

void SpectrumPicture::applySettings(const SpectrumSettings& settings) {
    _settings = settings.sanitized();
    _topDb = _settings.topDb;
    updateFrequencyRange();
    layoutAgain();
}

void SpectrumPicture::updateFrequencyRange() {
    double lo = _settings.minHz, hi = _settings.maxHz;
    _freqScale = _settings.freqScale;
    _thirdOctaveFirst = -1;
    if (_settings.thirdOctaveBars()) {
        // The same bands as the analyzer (analyzerSettings), so the labels
        // and the readout line up with the bars.
        const ThirdOctaveRange r = thirdOctaveRange(lo, hi);
        lo = r.loHz;
        hi = r.hiHz;
        _freqScale = FreqScaleLog;
        _thirdOctaveFirst = r.first;
    }
    // The analyzer stops at half the sample rate (BandMap::build).
    const double nyquist = (_sampleRate > 0 ? _sampleRate : 48000.0) * 0.5;
    _minHz = std::min(lo, nyquist - 1);
    _maxHz = std::min(hi, nyquist);
    _barLabels.text.clear();
}

void SpectrumPicture::setAppearance(bool dark, Colour hint) {
    _dark = dark;
    _hint = hint;
    layoutAgain();
}

void SpectrumPicture::setSize(Size size) {
    _size = size;
    layoutAgain();
}

bool SpectrumPicture::setSampleRate(double rate) {
    if (rate == _sampleRate) return false;
    _sampleRate = rate;
    updateFrequencyRange();
    layoutAgain();
    return true;
}

bool SpectrumPicture::setTopDb(double topDb) {
    if (topDb == _topDb) return false;
    _topDb = topDb;
    layoutAgain();
    return true;
}

void SpectrumPicture::layoutAgain() {
    _layoutKnown = false;
    _dbColumn = -1.0;
}

SpectrumPicture::Change SpectrumPicture::setLevels(const float* bars, const float* shadow, const float* peaks,
                                                   const float* side, size_t count) {
    // The same levels again (silence, or a peak line held over it): the
    // picture stands. Segments still glowing fade on without new levels.
    const auto same = [count](const std::vector<float>& shown, const float* next) {
        return next ? shown.size() == count && std::equal(shown.begin(), shown.end(), next) : shown.empty();
    };
    SpectrumValues& v = _values;
    if (count > 0 && !glowing() && same(v.bars, bars) && same(v.shadow, shadow) && same(v.peaks, peaks) && same(v.side, side)) {
        return Change::Nothing;
    }
    const bool relayout = count != v.bars.size();
    v.bars.assign(bars, bars + count);
    v.shadow.assign(shadow, shadow + count);
    v.peaks.assign(peaks, peaks + count);
    if (side) v.side.assign(side, side + count);
    else v.side.clear();
    if (relayout) layoutAgain();
    return relayout ? Change::Everything : Change::Levels;
}

void SpectrumPicture::resetReadout() {
    _readout.held = false;
    _readout.width = 0;
}

// --- Colours, text and scales ---

// Labels must stay readable whatever the grid looks like, so they do not
// take the grid's color or opacity (a theme's grid is often a dark grey
// meant to recede). They are the background pushed most of the way to
// white, or to black on a light background. Opacity 0 still hides the
// whole grid, labels included.
Colour SpectrumPicture::labelColour(double strength) const {
    if (_settings.gridOpacity <= 0) return withAlpha(ui::kBlack, 0.0);
    const Colour background = colours().background;
    return ui::mix(background, strength, ui::inkOn(background));
}

// Axis labels: monospaced, large enough to read at a glance next to a busy
// spectrum. The size is a setting (Text size).
Font SpectrumPicture::labelFont(Weight weight) const {
    Font font{static_cast<double>(_settings.textSize), weight};
    font.monospaced = true;
    return font;
}

// Fraction 0..1 across the plot for a given frequency, matching the
// analyzer's band mapping so gridlines line up with the bars.
double SpectrumPicture::fractionOf(double hz) const {
    const double lo = freqScalePos(_freqScale, _minHz), hi = freqScalePos(_freqScale, _maxHz);
    return (freqScalePos(_freqScale, hz) - lo) / (hi - lo);
}

double SpectrumPicture::hzAt(double fraction) const {
    const double lo = freqScalePos(_freqScale, _minHz), hi = freqScalePos(_freqScale, _maxHz);
    return freqScaleHz(_freqScale, lo + (hi - lo) * fraction);
}

// --- Layout ---

// The label margins, grown with the text size.
double SpectrumPicture::dbThick() const { return std::ceil(kDbThick * _settings.textSize / kLabelFontSize); }
double SpectrumPicture::freqThick() const { return std::ceil(kFreqThick * _settings.textSize / kLabelFontSize); }

// The dB guides, top line first: (level, label). Numbers only, as on studio
// analyzers; the topmost line names the unit.
SpectrumPicture::DbGuides SpectrumPicture::dbGuides(double top) const {
    DbGuides guides;
    const int range = _settings.rangeDb;
    const int step = range > 90 ? 20 : 10;
    const int first = static_cast<int>(std::floor(top / step) * step);   // at or below the top
    for (int db = first; db > top - range; db -= step) {
        guides.emplace_back(db, std::to_string(db) + (db == first && _settings.showDbUnit ? " dB" : ""));
    }
    return guides;
}

// Wide enough for every label beside the horizontal plot, the unit included.
// With auto gain also for the lowest top it can reach (the longest numbers),
// so the plot does not change width as the top moves.
double SpectrumPicture::dbColumnWidth() {
    if (_dbColumn >= 0.0) return _dbColumn;
    double widest = 0;
    const auto measure = [&](double top) {
        for (const auto& guide : dbGuides(top)) widest = std::max(widest, Canvas::textSize(guide.second, labelFont()).w);
    };
    measure(_topDb);
    if (_settings.autoGain) measure(AutoTop::Settings{}.minTopDb);
    _dbColumn = std::max(dbThick(), std::ceil(kDbLabelGap + widest + 2.0));
    return _dbColumn;
}

// Only the dB-label margin shortens the plot along the frequency axis (the
// frequency-label margin runs across the other axis), so its length is known
// before bar labels are laid out.
SpectrumPicture::Axes SpectrumPicture::axes() {
    const double w = _size.w - kMarginRight, h = _size.h - kMarginBottom;
    Axes a;
    if (_settings.orientation == OrientationVertical) {
        a.db = _settings.showDbGuides && h > 50.0;     // dB labels along the bottom
        a.freq = _settings.showFreqAxis && w > 80.0;   // freq labels along the right
        a.length = _size.h - marginBottom(true, a.db) - (a.db ? freqThick() : 0.0);
    } else {
        a.db = _settings.showDbGuides && w > 80.0;     // dB labels along the right
        a.freq = _settings.showFreqAxis && h > 50.0;   // freq labels along the bottom
        a.length = w - (a.db ? dbColumnWidth() : 0.0);
    }
    return a;
}

// Place the plot and its labels. Measures text, so it runs when something
// changed, not every frame.
void SpectrumPicture::layout() {
    if (_layoutKnown) return;
    _layoutKnown = true;
    _plotVisible = false;
    if (_values.bars.empty()) return;

    const bool vertical = _settings.orientation == OrientationVertical;
    const Axes a = axes();
    const double bottomEdge = marginBottom(vertical, a.db);
    const double w = _size.w - kMarginRight, h = _size.h - bottomEdge;
    // In a Suite column the plot ends where the column's plots end; the
    // labels stay beside it, the rest is left empty on the right.
    const auto extraFor = [&](double margin) {
        const double natural = kMarginRight + margin;
        return std::max(0.0, rightInset(natural) - natural);
    };
    double freqLength = a.length, rightMargin = 0, bottomMargin = 0;
    if (vertical) {
        bottomMargin = h - freqLength;
    } else {
        rightMargin = w - freqLength;
        const double extra = extraFor(rightMargin);
        rightMargin += extra;
        freqLength -= extra;
    }

    double freqMargin = vertical ? dbThick() : freqThick();
    if (a.freq && _settings.drawMode == DrawModeBars) {
        if (freqLength <= 1.0) return;
        layoutBarLabels(freqLength, vertical ? w : h);
        freqMargin = static_cast<double>(_barLabels.lanes) * _barLabels.laneSize + (vertical ? 4.0 : 2.0);
    }
    if (a.freq) (vertical ? rightMargin : bottomMargin) = freqMargin;
    if (vertical) rightMargin += extraFor(rightMargin);

    // The plot runs to the view's top and loud end; the dB label at the loud
    // end is kept whole inside the view.
    const double plotW = w - rightMargin, plotH = h - bottomMargin;
    if (plotW <= 1.0 || plotH <= 1.0) return;
    _plot = {vertical, 0.0, bottomEdge + bottomMargin, vertical ? plotH : plotW, vertical ? plotW : plotH};
    _axes = a;
    _plotVisible = true;
}

const SpectrumPlot* SpectrumPicture::plot() {
    layout();
    return _plotVisible ? &_plot : nullptr;
}

double SpectrumPicture::insetRight() const { return std::max(0.0, _size.w - _plot.rect().maxX()); }

int SpectrumPicture::autoBarCount() {
    const double pitch = _settings.drawMode == DrawModeCurve ? kCurvePointPitch : kAutoBarPitch;
    return std::clamp(static_cast<int>(std::floor(axes().length / pitch)), 16, kMaxBarCount);
}

// --- Drawing ---

void SpectrumPicture::drawStill(Canvas& canvas) {
    canvas.fillRect({0, 0, _size.w, _size.h}, colours().background);
    layout();
    if (_values.bars.empty()) {
        const std::string name = "Kathos Analyzer";
        const Font font{11.0};
        const Size size = Canvas::textSize(name, font);
        canvas.drawText(name, {(_size.w - size.w) / 2, (_size.h - size.h) / 2}, font, _hint);
        return;
    }
    if (!_plotVisible) return;
    // In bars mode the bars themselves mark the frequency axis, so each gets
    // a label instead of frequency gridlines.
    if (_axes.freq) {
        if (_settings.drawMode == DrawModeBars) drawBarLabels(canvas);
        else drawFreqAxis(canvas);
    }
    if (_axes.db) drawDbGuides(canvas);
}

SpectrumLevels::Frame SpectrumPicture::frame(double scale, double now) const {
    return {_plot, _values, _settings, colours().bar, _dark, scale, now};
}

void SpectrumPicture::drawLevels(Canvas& canvas, double scale, double now) {
    if (plot()) _levels.draw(canvas, frame(scale, now));
}

void SpectrumPicture::drawLevels(ui::SpectrumTrace& trace, double scale, double now) {
    if (plot()) _levels.draw(trace, frame(scale, now));
}

void SpectrumPicture::drawOverlay(Canvas& canvas, const Rect& toolbar, double now) {
    if (!plot()) return;
    if (_settings.drawMode == DrawModeCurve && !_settings.colorBarsOnly()) drawLegend(canvas);
    if (_settings.autoGain && _settings.showAutoTag) {
        ui::drawCornerTag(canvas, "AUTO", _plot.rect(), labelColour(kLabelStrength), colours().background, toolbar, ui::YAxis::Up);
    }
    if (_mouse) drawReadout(canvas, now);
}

// "Live" and "Peak hold" with their line styles, in the plot's top-left
// corner, so nothing has to be guessed. Left out where it would crowd.
void SpectrumPicture::drawLegend(Canvas& canvas) {
    if (!_settings.showLegend || _settings.gridOpacity <= 0 || _plot.freq < 280.0 || _plot.mag < 120.0) return;
    const Font font = labelFont();
    const Colour text = labelColour(kLabelStrength), level = colours().bar;
    constexpr double kSwatch = 16.0, kGap = 6.0, kSpacing = 18.0, kInset = 10.0;
    double x = _plot.x + kInset;
    const auto entry = [&](const std::string& name, double width, Colour colour) {
        const Size size = Canvas::textSize(name, font);
        const double y = _plot.rect().maxY() - kInset - size.h;
        line(canvas, {x, y + size.h / 2.0}, {x + kSwatch, y + size.h / 2.0}, {colour, width});
        x += kSwatch + kGap;
        canvas.drawText(name, {x, y}, font, text);
        x += size.w + kSpacing;
    };
    entry("Live", kLiveLineWidth, level);
    if (_settings.peakHold) entry("Peak hold", kPeakLineWidth, withAlpha(level, kPeakLineAlpha));
}

// dB guides: lines of constant magnitude across the frequency axis.
void SpectrumPicture::drawDbGuides(Canvas& canvas) {
    const Font font = labelFont();
    const Colour text = labelColour(kLabelStrength);
    const ui::Stroke stroke{withAlpha(colours().grid, _settings.gridOpacity / 100.0)};
    const double range = _settings.rangeDb, floorDb = _topDb - range;
    // Labels go top line first; one that would overlap the previous label is
    // left out (its line stays), so short panels keep every other one.
    double lastLabelEdge = std::numeric_limits<double>::max();
    constexpr double kLabelGap = 2.0;
    // Centred on the line, but kept whole at the view's edges.
    const auto centred = [](double at, double size, double length) {
        return std::max(0.0, std::min(at - size / 2, length - size));
    };
    for (const auto& [db, label] : dbGuides(_topDb)) {
        const double v = (db - floorDb) / range;
        const Size size = Canvas::textSize(label, font);
        const double at = std::round((_plot.vertical ? _plot.x : _plot.y) + v * _plot.mag) + 0.5;
        // Lower levels run to the left on a vertical plot.
        const double extent = _plot.vertical ? size.w : size.h;
        const double start = centred(at, extent, _plot.vertical ? _size.w : _size.h);
        const Rect p = _plot.rect();
        if (_plot.vertical) line(canvas, {at, p.y}, {at, p.maxY()}, stroke);
        else line(canvas, {p.x, at}, {p.maxX(), at}, stroke);
        if (start + extent + kLabelGap > lastLabelEdge) continue;
        lastLabelEdge = start;
        canvas.drawText(label, _plot.vertical ? Point{start, kMarginBottom + (p.y - kMarginBottom - size.h) / 2}
                                              : Point{p.maxX() + kDbLabelGap, start}, font, text);
    }
}

// Frequency axis: lines of constant frequency across the magnitude axis.
void SpectrumPicture::drawFreqAxis(Canvas& canvas) {
    const std::vector<double> ticks = freqAxisTicks();
    const bool linear = _freqScale == FreqScaleLinear;
    const Colour grid = colours().grid;
    const double opacity = _settings.gridOpacity / 100.0;
    for (double f : ticks) {
        const double at = std::round(_plot.freq * fractionOf(f)) + 0.5;
        // Decades (100 Hz, 1 kHz, 10 kHz) stand out; the lines between are fainter.
        const bool major = linear || isAbout(mantissaOf(f), 1.0);
        const Point from = _plot.vertical ? Point{_plot.x, _plot.y + at} : Point{_plot.x + at, _plot.y};
        const Point to = _plot.vertical ? Point{_plot.x + _plot.mag, from.y} : Point{from.x, _plot.y + _plot.mag};
        line(canvas, from, to, {withAlpha(grid, opacity * (major ? kDecadeGridAlpha : kMinorGridAlpha))});
    }

    // Labels are centred on their line but clamped inside the plot, so the
    // range ends stay labelled. On log scales decades go first, then 2x and
    // 5x, then 3x, 4x, 6x and 8x (20 30 40 50 60 80 100 200 ... 20k); a label
    // that would come too close to one already placed is left out, so narrow
    // panels and the squeezed bass of the soft-log scale keep only the first tiers.
    struct Placed {
        std::string label;
        Size size;
        double start, extent;
        bool decade;
    };
    const auto font = [&](bool decade) { return labelFont(decade ? Weight::Semibold : Weight::Regular); };
    const auto place = [&](double f) {
        Placed p;
        p.label = f >= 1000.0 ? printed("%gk", f / 1000.0) : printed("%g", f);
        p.decade = !linear && isAbout(mantissaOf(f), 1.0);
        p.size = Canvas::textSize(p.label, font(p.decade));
        p.extent = _plot.vertical ? p.size.h : p.size.w;
        p.start = std::max(0.0, std::min(_plot.freq * fractionOf(f) - p.extent / 2, _plot.freq - p.extent));
        return p;
    };
    const auto tierOf = [&](double f) {
        if (linear) return 1;
        const double m = mantissaOf(f);
        if (isAbout(m, 1.0)) return 1;
        if (isAbout(m, 2.0) || isAbout(m, 5.0)) return 2;
        for (double k : {3.0, 4.0, 6.0, 8.0}) {
            if (isAbout(m, k)) return 3;
        }
        return 4;   // gridline only
    };
    const double pad = _plot.vertical ? 6.0 : 14.0;
    std::vector<Placed> placed;
    for (int tier = 1; tier <= 3; ++tier) {
        for (double f : ticks) {
            if (tierOf(f) != tier) continue;
            const Placed p = place(f);
            const bool clear = std::none_of(placed.begin(), placed.end(), [&](const Placed& q) {
                return p.start < q.start + q.extent + pad && q.start < p.start + p.extent + pad;
            });
            if (clear) placed.push_back(p);
        }
    }
    for (const Placed& p : placed) {
        const Point at = _plot.vertical ? Point{_plot.x + _plot.mag + 5, _plot.y + p.start}
                                        : Point{_plot.x + p.start, kMarginBottom + (_plot.y - kMarginBottom - p.size.h) / 2 + 1};
        canvas.drawText(p.label, at, font(p.decade), labelColour(p.decade ? kDecadeLabelStrength : kLabelStrength));
    }
}

// Gridline frequencies, ascending. Log scales use 1..9 x 10^e, adding 1.5x
// (and 1.25x/1.75x) when that decade's 1x..2x span is wide enough, so the top
// octave (10k-20k) is not left empty. Linear scale uses a round step ~50px apart.
std::vector<double> SpectrumPicture::freqAxisTicks() const {
    std::vector<double> ticks;
    if (_plot.freq <= 1.0) return ticks;
    if (_freqScale == FreqScaleLinear) {
        const double target = (_maxHz - _minHz) * 50.0 / _plot.freq;  // Hz per ~50px
        const double power = std::pow(10.0, std::floor(std::log10(target)));
        double step = 10.0 * power;
        for (double m : {5.0, 2.0, 1.0}) {
            if (m * power >= target) step = m * power;
        }
        for (double f = std::ceil(_minHz / step) * step; f <= _maxHz + 0.5; f += step) ticks.push_back(f);
        return ticks;
    }
    for (int e = 1; e <= 5; ++e) {
        const double decade = std::pow(10.0, e);
        // Per decade: the soft-log scale squeezes the low ones.
        const double oneToTwo = _plot.freq * (fractionOf(2.0 * decade) - fractionOf(decade));
        std::vector<double> mantissas = {1, 2, 3, 4, 5, 6, 7, 8, 9};
        if (oneToTwo >= 48.0) mantissas.push_back(1.5);
        if (oneToTwo >= 120.0) mantissas.insert(mantissas.end(), {1.25, 1.75});
        std::sort(mantissas.begin(), mantissas.end());
        for (double m : mantissas) {
            const double f = m * decade;
            if (f >= _minHz && f <= _maxHz) ticks.push_back(f);
        }
    }
    return ticks;
}

// --- Bar labels ---

namespace {
Font barLabelFont(const SpectrumSettings& s) { return {static_cast<double>(s.textSize - 1)}; }
}

// Label text matches the analyzer's band centres: geometric mean of the band
// edges on a log scale (fraction (i + 0.5) / n), arithmetic mean on linear.
void SpectrumPicture::makeBarLabels() {
    const size_t n = _values.bars.size();
    if (_barLabels.text.size() == n) return;
    _barLabels.text.clear();
    double width = 0, height = 0;
    for (size_t i = 0; i < n; ++i) {
        const int iso = _thirdOctaveFirst + static_cast<int>(i);
        std::string label = _thirdOctaveFirst >= 0 && iso < kThirdOctaveCount
                                ? kThirdOctaveNames[iso]
                                : compactHz(hzAt((static_cast<double>(i) + 0.5) / static_cast<double>(n)));
        const Size size = Canvas::textSize(label, barLabelFont(_settings));
        width = std::max(width, size.w);
        height = std::max(height, size.h);
        _barLabels.text.push_back(std::move(label));
    }
    _barLabels.maxWidth = std::ceil(width);
    _barLabels.height = std::ceil(height);
}

// One lane when every bar fits a label; otherwise two staggered lanes and,
// if still too dense, a label every Nth bar. `cross`: the room across them.
void SpectrumPicture::layoutBarLabels(double length, double cross) {
    makeBarLabels();
    const bool vertical = _settings.orientation == OrientationVertical;
    BarLabels& b = _barLabels;
    const double slot = length / static_cast<double>(b.text.size());
    const double need = (vertical ? b.height : b.maxWidth + 3.0) + 1.0;
    const bool roomForTwo = cross >= (vertical ? 160.0 : 90.0);
    b.laneSize = vertical ? b.maxWidth + 4.0 : b.height;
    b.lanes = slot >= need || !roomForTwo ? 1 : 2;
    b.stride = std::max<size_t>(1, static_cast<size_t>(std::ceil(need / (static_cast<double>(b.lanes) * slot))));
}

void SpectrumPicture::drawBarLabels(Canvas& canvas) {
    const BarLabels& b = _barLabels;
    const Font font = barLabelFont(_settings);
    const Colour colour = labelColour(kLabelStrength);
    const double slot = _plot.freq / static_cast<double>(b.text.size());
    double laneEnd[2] = {-1000.0, -1000.0};
    for (size_t i = 0, k = 0; i < b.text.size(); i += b.stride, ++k) {
        const std::string& label = b.text[i];
        const Size size = Canvas::textSize(label, font);
        const double extent = _plot.vertical ? size.h : size.w;
        const size_t lane = b.lanes > 1 ? k % 2 : 0;

        // Centre on the bar, clamp inside the plot, skip on collision.
        const double start = std::max(0.0, std::min((static_cast<double>(i) + 0.5) * slot - extent / 2, _plot.freq - extent));
        if (start < laneEnd[lane] + 1.0) continue;
        laneEnd[lane] = start + extent;
        const double across = static_cast<double>(lane) * b.laneSize;
        canvas.drawText(label, _plot.vertical ? Point{_plot.x + _plot.mag + 4.0 + across, _plot.y + start}
                                              : Point{_plot.x + start, _plot.y - 1.0 - across - b.laneSize}, font, colour);
    }
}

// --- Readout ---

// The live level (0..1) at a frequency fraction, between the curve's knots.
double SpectrumPicture::levelAt(double fraction) const {
    const std::vector<float>& bars = _values.bars;
    const double last = static_cast<double>(bars.size() - 1);
    const double x = fraction * static_cast<double>(bars.size()) - 0.5;
    const double lower = std::clamp(std::floor(x), 0.0, last);
    const double u = std::clamp(x - lower, 0.0, 1.0);
    const double a = bars[static_cast<size_t>(lower)], b = bars[static_cast<size_t>(std::min(lower + 1, last))];
    return std::clamp(a * (1.0 - u) + b * u, 0.0, 1.0);
}

// The level the readout shows for level `live`: held, then falling, and taken
// afresh when the mouse moves to another frequency.
double SpectrumPicture::heldLevel(double live, double fraction, double now) {
    Readout& r = _readout;
    const double pixel = 1.0 / std::max(_plot.freq, 1.0);
    if (!r.held || std::fabs(fraction - r.fraction) > pixel * 0.5) {
        r.held = true;
        r.fraction = fraction;
        r.level = live;
        r.roseAt = now;
    } else if (live >= r.level) {
        r.level = live;
        r.roseAt = now;
    } else if (now - r.roseAt > kReadoutHoldSeconds) {
        const double dt = std::clamp(now - r.drawnAt, 0.0, 0.1);
        r.level = std::max(live, r.level - kReadoutFallDbPerSec * dt / _settings.rangeDb);
    }
    r.drawnAt = now;
    return r.level;
}

// Under the mouse: dashed crosshair through the live curve, a dot on it, a
// box with frequency, note and level, and the frequency on the axis. The
// crosshair and the dot follow the curve; the box sits by the mouse and its
// level is held (heldLevel), so it can be read while the music moves.
void SpectrumPicture::drawReadout(Canvas& canvas, double now) {
    const Rect plot = _plot.rect();
    const Point mouse = *_mouse;
    if (mouse.x < plot.x || mouse.x > plot.maxX() || mouse.y < plot.y || mouse.y > plot.maxY()) return;   // over the labels
    double t = (_plot.vertical ? mouse.y - _plot.y : mouse.x - _plot.x) / _plot.freq;
    double level;
    if (_settings.drawMode == DrawModeBars) {
        // The bar under the mouse: its level, at its centre frequency.
        const size_t n = _values.bars.size();
        const size_t i = std::min(static_cast<size_t>(t * static_cast<double>(n)), n - 1);
        t = (static_cast<double>(i) + 0.5) / static_cast<double>(n);
        level = std::clamp(static_cast<double>(_values.bars[i]), 0.0, 1.0);
    } else {
        level = levelAt(t);
    }
    const double held = heldLevel(level, t, now);
    const double hz = hzAt(t);
    // The true level: the drawing is tilted by the slope around 1 kHz (a
    // viewing aid), the number is not. Bars were tilted at their centre
    // frequency, which is `hz` for a bar.
    const double tilt = hz > 0.0 ? _settings.slopeTenths / 10.0 * std::log2(hz / 1000.0) : 0.0;
    const double floorDb = _topDb - _settings.rangeDb - tilt;

    const Colour base = colours().bar, background = colours().background, ink = ui::inkOn(background);

    // Crosshair, pixel aligned.
    const Point p = _plot.at(t, level);
    const Point cross{std::round(p.x) + 0.5, std::round(p.y) + 0.5};
    canvas.moveTo({cross.x, plot.y});
    canvas.lineTo({cross.x, plot.maxY()});
    canvas.moveTo({plot.x, cross.y});
    canvas.lineTo({plot.maxX(), cross.y});
    ui::Stroke dashed{withAlpha(ink, 0.35)};
    dashed.dash = dashed.gap = 3.0;
    canvas.stroke(dashed);

    // The point on the live curve.
    constexpr double kDot = 4.0;
    canvas.fillEllipse({p.x - kDot, p.y - kDot, 2 * kDot, 2 * kDot}, background);
    canvas.strokeCircle(p, kDot, {base, kLiveLineWidth});

    // Box: "702 Hz  F5 +9¢  -21.6 dB", the note in the theme colour.
    const Font font = labelFont(Weight::Medium);
    const std::vector<ui::TextRun> text{
        {readoutHz(hz) + "   ", font, ink},
        {noteAndCents(hz) + "   ", font, base},
        {held <= 0.0 ? printed("< %.0f dB", floorDb) : printed("%.1f dB", floorDb + held * _settings.rangeDb), font, ink},
    };
    const Size size = Canvas::textSize(text);
    constexpr double kPadX = 10.0, kPadY = 6.0, kOff = 14.0;
    _readout.width = std::max(_readout.width, std::ceil(size.w) + 2 * kPadX);
    const double w = _readout.width, h = std::ceil(size.h) + 2 * kPadY;
    // By the mouse, not by the curve: it stays where you look.
    double x = mouse.x + kOff, y = mouse.y + kOff;
    if (x + w > plot.maxX()) x = mouse.x - kOff - w;
    if (y + h > plot.maxY()) y = mouse.y - kOff - h;
    x = std::clamp(x, plot.x, std::max(plot.x, plot.maxX() - w));
    y = std::clamp(y, plot.y, std::max(plot.y, plot.maxY() - h));
    canvas.addRoundedRect({x, y, w, h}, 6);
    canvas.fill(withAlpha(background, 0.92));
    canvas.addRoundedRect({x, y, w, h}, 6);
    canvas.stroke({withAlpha(ink, 0.18)});
    canvas.drawText(text, {x + kPadX, y + kPadY});

    // The frequency on the axis, over the labels there.
    if (!_axes.freq || _settings.drawMode != DrawModeCurve) return;
    const std::string tag = hz >= 1000.0 ? printed("%.2fk", hz / 1000.0) : printed("%.0f", hz);
    const Font tagFont = labelFont(Weight::Semibold);
    const Size ts = Canvas::textSize(tag, tagFont);
    Rect pill{0, 0, std::ceil(ts.w) + 10.0, std::ceil(ts.h) + 2.0};
    if (_plot.vertical) {
        // Kept inside the view: the label column can be narrower than the tag.
        pill.x = std::min(plot.maxX() + 3.0, _size.w - pill.w);
        pill.y = std::round(cross.y - pill.h / 2.0);
    } else {
        // std::clamp would be undefined when the plot is narrower than the tag.
        pill.x = std::max(plot.x, std::min(std::round(cross.x - pill.w / 2.0), plot.maxX() - pill.w));
        pill.y = kMarginBottom + (plot.y - kMarginBottom - pill.h) / 2.0 + 1.0;
    }
    canvas.addRoundedRect(pill, 4);
    canvas.fill(withAlpha(ink, 0.9));
    canvas.drawText(tag, {pill.x + 5.0, pill.y + 1.0}, tagFont, background);
}

} // namespace kathos::spectrum
