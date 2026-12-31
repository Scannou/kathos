//
//  SpectrogramPicture.cpp
//  kathos-render (ported from foo_jl_spectrogram_mac SpectrogramView.mm)
//

#include "kathos/render/SpectrogramPicture.h"

#include "kathos/render/ColourMix.h"
#include "kathos/render/CornerTag.h"
#include "kathos/render/FrequencyText.h"

#include <kathos/core/AutoTop.h>
#include <kathos/pitch/Notes.h>

#include <algorithm>
#include <cmath>

namespace kathos::spectrogram {

using ui::Canvas;
using ui::Colour;
using ui::Font;
using ui::Point;
using ui::printed;
using ui::Rect;
using ui::Size;
using ui::Weight;
using ui::withAlpha;

namespace {

// Right of the plot: a gap, the frequency labels, then the dB color scale
// (bar, then its labels). Label widths follow the font size.
constexpr double kAxisGap = 6.0;      // plot edge to frequency labels
constexpr double kLegendGap = 8.0;    // frequency labels to the color bar
constexpr double kBarWidth = 7.0;
constexpr double kBarLabelGap = 5.0;  // color bar to its labels
constexpr double kEdgeGap = 4.0;      // labels to the panel's right edge
constexpr double kAxisRowPad = 3.0;   // above and below the frequency labels (horizontal)

// Label colors, as in Kathos Analyzer: the background pushed most
// of the way to white (or black on a light background), decades further.
constexpr double kLabelStrength = 0.62;
constexpr double kDecadeLabelStrength = 0.92;

// Frequency labels are at most four characters ("12k5"); the font is
// monospaced, so the size of this fits them all.
const char* const kWidestFrequency = "00k0";

bool isDecade(double hz) {
    const double e = std::log10(hz);
    return std::fabs(e - std::round(e)) < 1e-9;
}

// Room above and below the color bar that keeps its end labels inside.
double barInset(double labelHeight) { return std::ceil(labelHeight / 2.0) + 1.0; }

// Exact readout for the probe; finer than the axis labels.
std::string probeHz(double f) {
    if (f >= 1000.0) return printed("%.2f kHz", f / 1000.0);
    return printed(f >= 100.0 ? "%.0f Hz" : "%.1f Hz", f);
}

} // namespace

void SpectrogramPicture::applySettings(const SpectrogramSettings& settings) {
    _settings = settings.sanitized();
    _topDb = _settings.topDb;
    buildLut(_settings, _lut);
}

// --- Colours and text ---

uint32_t SpectrogramPicture::songInk() const { return ui::luminance(Colour(_lut[0])) < 0.5 ? 0xFFFFFFFFu : 0xFF000000u; }

Colour SpectrogramPicture::labelColour(double strength) const {
    return ui::mix(background(), strength, ui::inkOn(background()));
}

Font SpectrogramPicture::freqFont(Weight weight) const {
    Font font{static_cast<double>(_settings.freqFontSize), weight};
    font.monospaced = true;
    return font;
}

Font SpectrogramPicture::dbFont() const {
    Font font{static_cast<double>(_settings.dbFontSize)};
    font.monospaced = true;
    return font;
}

Colour SpectrogramPicture::lutColour(uint32_t entry) const {
    return isDisplayP3Map(_settings.colormap) ? entry : srgbToDisplayP3(entry);
}

// --- Layout ---

// Room the frequency labels take beside the plot: a column right of it
// (vertical), a row below it (horizontal); none when they sit inside it.
double SpectrogramPicture::axisColumn() const {
    return !horizontal() && _drawAxis && !_settings.freqLabelsInside ? _axisWidth : 0.0;
}
double SpectrogramPicture::axisRow() const {
    return horizontal() && _drawAxis && !_settings.freqLabelsInside ? _axisHeight : 0.0;
}

// Vertical: the frequency labels in a column right of the plot, before the dB
// scale. Horizontal: in a row below the plot, as in Kathos Analyzer. The dB
// scale is right of the plot either way.
void SpectrogramPicture::layout() {
    const double minAxisHeight = horizontal() ? 80.0 : 60.0, minAxisWidth = horizontal() ? 120.0 : 200.0;
    const double minLegendWidth = horizontal() ? 200.0 : 280.0;
    _drawAxis = _settings.showFreqAxis && _size.h >= minAxisHeight && _size.w >= minAxisWidth;
    _drawLegend = _settings.showLegend && _size.h >= 60.0 && _size.w >= minLegendWidth;
    const Size label = Canvas::textSize(kWidestFrequency, freqFont(Weight::Semibold));
    _axisWidth = kAxisGap + std::ceil(label.w);
    _axisHeight = std::ceil(label.h) + 2.0 * kAxisRowPad;

    const double bottom = axisRow();
    const double height = std::floor(_size.h - bottom);
    _dbLabels = dbLabels(_topDb, height);
    double legend = 0.0;
    if (_drawLegend) {
        double widest = 0.0;
        const auto measure = [&](const DbLabels& labels) {
            for (const auto& l : labels) widest = std::max(widest, Canvas::textSize(l.second, dbFont()).w);
        };
        measure(_dbLabels);
        // With auto gain also the labels of the lowest top it can reach, so
        // the plot does not change size as it moves.
        if (_settings.autoGain) measure(dbLabels(AutoTop::Settings{}.minTopDb, height));
        legend = kLegendGap + kBarWidth + kBarLabelGap + std::ceil(widest) + kEdgeGap;
    }
    // In a Suite column the plot ends where the column's plots end; the
    // labels stay beside it, the rest is left empty on the right.
    const double right = rightInset(axisColumn() + legend);
    _plot = {0.0, bottom, std::max(0.0, std::floor(_size.w - right)), std::max(0.0, height)};
}

// dB levels to label on the color bar for a panel of `height` points. The top
// label carries the unit, as in Kathos Analyzer.
SpectrogramPicture::DbLabels SpectrogramPicture::dbLabels(double top, double height) const {
    const double labelH = Canvas::textSize("0", dbFont()).h;
    const double barH = height - 2.0 * barInset(labelH);
    int step = 60;
    for (int s : {30, 20, 10}) {
        if (barH * s / _settings.rangeDb >= labelH + 4.0) step = s;
    }
    DbLabels labels;
    for (int db = static_cast<int>(std::floor(top / step)) * step; db >= top - _settings.rangeDb; db -= step) {
        labels.emplace_back(db, std::to_string(db) + (labels.empty() && _settings.showDbUnit ? " dB" : ""));
    }
    return labels;
}

bool SpectrogramPicture::setTopDb(double topDb) {
    if (topDb == _topDb) return false;
    _topDb = topDb;
    // The labels move along the bar; the legend keeps its width.
    _dbLabels = dbLabels(_topDb, _plot.h);
    return _drawLegend;
}

// Frequencies to label, chosen so labels stay at least `gap` points apart
// along the frequency axis. Round numbers win: decades first, then 2 and 5,
// then the rest.
std::vector<double> SpectrogramPicture::labelFrequencies(double gap) const {
    struct Candidate { double hz; int rank; };
    std::vector<Candidate> candidates;
    const double length = frequencyLength(), lo = _settings.minHz, hi = _settings.maxHz;

    if (_settings.freqScale == SpectrogramEngine::ScaleLinear) {
        const double target = (hi - lo) * (gap * 2.5) / length;  // Hz per label slot
        const double power = std::pow(10.0, std::floor(std::log10(target)));
        double step = 10.0 * power;
        for (double m : {5.0, 2.0, 1.0}) {
            if (m * power >= target) step = m * power;
        }
        for (double f = std::ceil(lo / step) * step; f <= hi + 0.5; f += step) candidates.push_back({f, 0});
    } else {
        static constexpr Candidate kMantissas[] = {
            {1, 0}, {2, 1}, {5, 1}, {3, 2}, {4, 3}, {7, 3}, {1.5, 4}, {6, 4}, {8, 4}, {9, 5}
        };
        for (int e = 0; e <= 5; ++e) {
            const double decade = std::pow(10.0, e);
            for (const Candidate& m : kMantissas) {
                const double f = m.hz * decade;
                if (f >= lo && f <= hi) candidates.push_back({f, m.rank});
            }
        }
    }
    std::stable_sort(candidates.begin(), candidates.end(),
                     [](const Candidate& a, const Candidate& b) { return a.rank < b.rank; });

    std::vector<double> chosen, taken;
    for (const Candidate& c : candidates) {
        const double at = SpectrogramEngine::fractionForHz(_settings.freqScale, lo, hi, c.hz) * length;
        if (std::any_of(taken.begin(), taken.end(), [&](double t) { return std::fabs(t - at) < gap; })) continue;
        taken.push_back(at);
        chosen.push_back(c.hz);
    }
    return chosen;
}

// --- Drawing ---

void SpectrogramPicture::drawOverlay(Canvas& canvas, const Rect& toolbar) const {
    if (_plot.w < 1.0 || _plot.h < 1.0) return;
    if (_drawAxis || _settings.gridOpacity > 0) drawFrequencyAxis(canvas);
    if (_drawLegend) drawLegend(canvas);
    if (_settings.autoGain && _settings.showAutoTag) {
        ui::drawCornerTag(canvas, "AUTO", _plot, labelColour(kLabelStrength), background(), toolbar, ui::YAxis::Up);
    }
    if (_probe) drawProbe(canvas);
}

double SpectrogramPicture::lineAt(double along) const {
    const double from = horizontal() ? _plot.x : _plot.y;
    return std::min(std::floor(from + along), from + frequencyLength() - 1.0) + 0.5;
}

void SpectrogramPicture::strokeAcross(Canvas& canvas, double at, const ui::Stroke& stroke) const {
    canvas.moveTo(horizontal() ? Point{at, _plot.y} : Point{_plot.x, at});
    canvas.lineTo(horizontal() ? Point{at, _plot.maxY()} : Point{_plot.maxX(), at});
    canvas.stroke(stroke);
}

void SpectrogramPicture::drawFrequencyAxis(Canvas& canvas) const {
    const Rect& p = _plot;
    const Size widest = Canvas::textSize(kWidestFrequency, freqFont(Weight::Semibold));
    const ui::Stroke grid{withAlpha(panel().grid, _settings.gridOpacity / 100.0)};
    const auto within = [](double at, double lo, double hi) { return std::max(lo, std::min(at, hi)); };

    // Labels side by side need their width as the gap; stacked, their height.
    for (double hz : labelFrequencies(horizontal() ? widest.w + 8.0 : widest.h + 2.0)) {
        const double along =
            SpectrogramEngine::fractionForHz(_settings.freqScale, _settings.minHz, _settings.maxHz, hz) * frequencyLength();
        if (_settings.gridOpacity > 0) strokeAcross(canvas, lineAt(along), grid);
        if (!_drawAxis) continue;

        const std::string text = ui::compactHz(hz);
        const bool decade = isDecade(hz);
        const Font font = freqFont(decade ? Weight::Semibold : Weight::Regular);
        const Size size = Canvas::textSize(text, font);
        Point at;
        if (_settings.freqLabelsInside) {
            // Over the plot's right (vertical) or bottom (horizontal) edge, on
            // a backing of the panel colour so they read over the picture.
            at = horizontal() ? Point{within(p.x + along - size.w / 2.0, p.x + 2.0, p.maxX() - size.w - 2.0), p.y + kAxisRowPad}
                              : Point{p.maxX() - size.w - kAxisGap, within(p.y + along - size.h / 2.0, p.y, p.maxY() - size.h)};
            canvas.addRoundedRect(Rect{at.x, at.y, size.w, size.h}.inset(-2.0, 0.0), 2.0);
            canvas.fill(withAlpha(background(), 0.7));
        } else if (horizontal()) {
            // Centred under its frequency, kept whole within the plot's width.
            at = {within(p.x + along - size.w / 2.0, p.x, p.maxX() - size.w), p.y - _axisHeight + kAxisRowPad};
        } else {
            at = {p.maxX() + kAxisGap, within(p.y + along - widest.h / 2.0, 0.0, _size.h - widest.h)};
        }
        canvas.drawText(text, at, font, labelColour(decade ? kDecadeLabelStrength : kLabelStrength));
    }
}

// Color bar beside the frequency labels with the dB level each color stands for.
void SpectrogramPicture::drawLegend(Canvas& canvas) const {
    const Font font = dbFont();
    const double labelH = Canvas::textSize("0", font).h, inset = barInset(labelH);
    const Rect bar{_plot.maxX() + axisColumn() + kLegendGap, _plot.y + inset, kBarWidth, _plot.h - 2.0 * inset};
    if (bar.h < 20.0) return;

    constexpr int kStops = 33;
    std::vector<ui::GradientStop> stops;
    stops.reserve(kStops);
    for (int i = 0; i < kStops; ++i) {
        const double level = static_cast<double>(i) / (kStops - 1);
        stops.push_back({level, lutColour(_lut[std::lround(level * (kLutSize - 1))])});
    }
    {
        const Canvas::Scope scope(canvas);
        canvas.clip(bar);
        canvas.linearGradient({bar.x, bar.y}, {bar.x, bar.maxY()}, stops);
    }
    const double floorDb = _topDb - _settings.rangeDb;
    for (const auto& [db, text] : _dbLabels) {
        const double y = bar.y + bar.h * (db - floorDb) / _settings.rangeDb;
        canvas.drawText(text, {bar.maxX() + kBarLabelGap, y - labelH / 2.0}, font, labelColour(kLabelStrength));
    }
}

// Marker line across the plot at the cursor's frequency, plus a label box
// beside the cursor (flipped to stay inside the view).
void SpectrogramPicture::drawProbe(Canvas& canvas) const {
    const Point mouse = *_probe;
    const double length = frequencyLength();
    const double t = std::clamp((horizontal() ? mouse.x - _plot.x : mouse.y - _plot.y) / length, 0.0, 1.0);

    // Marker in the colormap's accent, over a soft line of the panel
    // background so it stays visible on parts of the picture of that color.
    const Colour accent = lutColour(accentColor(_lut));
    const double at = lineAt(t * length);
    strokeAcross(canvas, at, {withAlpha(background(), 0.55), 3.0});
    strokeAcross(canvas, at, {accent});

    // Box as in Kathos Analyzer: "702 Hz   F5", the note in the accent.
    const double hz = SpectrogramEngine::hzForFraction(_settings.freqScale, _settings.minHz, _settings.maxHz, t);
    const int note = pitch::nearestNote(hz).note;
    const Font font = freqFont(Weight::Medium);
    const std::vector<ui::TextRun> text{
        {probeHz(hz) + "   ", font, ui::inkOn(background())},
        {note < 0 ? std::string() : pitch::noteNameText(note), font, accent},
    };
    const Size size = Canvas::textSize(text);
    constexpr double kPadX = 8.0, kPadY = 4.0, kOff = 10.0;
    const double w = std::ceil(size.w) + 2 * kPadX, h = std::ceil(size.h) + 2 * kPadY;
    double x = mouse.x + kOff, y = mouse.y + kOff;
    if (x + w > _size.w) x = mouse.x - kOff - w;
    if (y + h > _size.h) y = mouse.y - kOff - h;
    x = std::max(0.0, std::min(x, _size.w - w));
    y = std::max(0.0, std::min(y, _size.h - h));
    canvas.addRoundedRect({x, y, w, h}, 5);
    canvas.fill(withAlpha(background(), 0.92));
    canvas.addRoundedRect({x, y, w, h}, 5);
    canvas.stroke({withAlpha(accent, 0.5)});
    canvas.drawText(text, {x + kPadX, y + kPadY});
}

} // namespace kathos::spectrogram
