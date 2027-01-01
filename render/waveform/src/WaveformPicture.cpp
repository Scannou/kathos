//
//  WaveformPicture.cpp
//  kathos-render
//

#include "kathos/render/WaveformPicture.h"

#include "kathos/render/BarMarks.h"
#include "kathos/render/ColourMix.h"
#include "kathos/render/CornerTag.h"
#include "kathos/render/TextBox.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace kathos::waveform {

using ui::Canvas;
using ui::Colour;
using ui::Font;
using ui::Point;
using ui::Rect;
using ui::Size;
using ui::withAlpha;

namespace {

constexpr double kLabelGap = 6.0;    // the plot to its level labels
constexpr double kEdgeGap = 4.0;     // labels to the panel's right edge
constexpr double kTimeRowPad = 2.0;  // above and below the time labels
constexpr double kMinPlotWidth = 80.0;   // to line up with another plot
constexpr double kMinTimeGap = 70.0;     // between the lines of the time grid

// Points along a lane's edges for the full scale marks, and between two lanes.
constexpr double kMarkHeight = 3.0;
constexpr double kMarkWidth = 2.0;
constexpr double kLaneGap = 2.0;

// The shades (see shade()) of a solid wave: inside its RMS level the colour itself,
// and outside.
constexpr double kBodyShade = 0.5;
constexpr double kDimmedShade = 0.25;

constexpr double kLabelAlpha = 0.65;

uint32_t blend(uint32_t from, uint32_t to, double share) {
    const auto t = static_cast<uint32_t>(std::lround(std::clamp(share, 0.0, 1.0) * 256.0));
    uint32_t out = 0xFF000000u;
    for (int shift = 0; shift <= 16; shift += 8) {
        const uint32_t a = (from >> shift) & 0xFF, b = (to >> shift) & 0xFF;
        out |= ((a * (256 - t) + b * t + 128) >> 8) << shift;
    }
    return out;
}

// Shades of a colour, from the background (0) through the colour itself (0.5) to
// white, or to black on a light background (1).
uint32_t shade(const WaveformPicture::Ink& ink, uint32_t colour, double at) {
    if (at <= 0.5) return blend(ink[ColorBackground], colour, 2.0 * at);
    return blend(colour, ui::luminance(Colour(ink[ColorBackground])) < 0.5 ? 0xFFFFFFFFu : 0xFF000000u, 2.0 * at - 1.0);
}

// The layers from the back to the front, lows, mids and highs: how much each
// covers of what is behind it, and its shade where all are of one colour.
constexpr double kLayerShare[kBandCount] = {1.0, 0.75, 0.85};
constexpr double kLayerShade[kBandCount] = {0.36, 0.52, 0.86};
// The whole wave behind them.
constexpr double kOutlineShade = 0.18;

// The shades of a glow, by the distance from the middle: that many steps, up to
// kGlowReach RMS levels.
constexpr size_t kGlowSteps = 128;
constexpr double kGlowReach = 4.0;
constexpr double kGlowPeaks = 0.13;    // the shade far out ...
constexpr double kGlowMiddle = 0.74;   // ... and in the middle

const std::array<double, kGlowSteps>& glowShades() {
    static const std::array<double, kGlowSteps> shades = [] {
        std::array<double, kGlowSteps> out{};
        for (size_t i = 0; i < kGlowSteps; ++i) {
            const double x = kGlowReach * static_cast<double>(i) / static_cast<double>(kGlowSteps - 1);
            out[i] = kGlowPeaks + (kGlowMiddle - kGlowPeaks) * std::exp(-0.9 * x * x);
        }
        return out;
    }();
    return shades;
}

uint32_t waveColour(const Lane& lane, const WaveformPicture::Ink& ink, int mode) {
    if (mode != ColorBands) return ink[ColorWave];
    const auto shares = bandShares(lane.bands);
    uint32_t out = 0xFF000000u;
    for (int shift = 0; shift <= 16; shift += 8) {
        double v = 0.5;
        for (int b = 0; b < kBandCount; ++b) v += shares[static_cast<size_t>(b)] * ((ink[static_cast<size_t>(ColorLow + b)] >> shift) & 0xFF);
        out |= std::min(255u, static_cast<uint32_t>(v)) << shift;
    }
    return out;
}

// How much of pixel row `row` lies between `top` and `bottom`.
double covered(int row, double top, double bottom) {
    return std::clamp(std::min(row + 1.0, bottom) - std::max(static_cast<double>(row), top), 0.0, 1.0);
}

const char* laneName(int channels, int lane) {
    switch (channels) {
        case ChannelsLeftRight: return lane == 0 ? "L" : "R";
        case ChannelsMidSide: return lane == 0 ? "M" : "S";
        case ChannelsMid: return "M";
        case ChannelsLeft: return "L";
        case ChannelsRight: return "R";
        default: return "S";
    }
}

} // namespace

void WaveformPicture::applySettings(const WaveformSettings& settings) {
    _settings = settings.sanitized();
    _topDb = _settings.topDb;
    _levels = LevelMap(_settings);
}

bool WaveformPicture::setTopDb(double topDb) {
    if (topDb == _topDb) return false;
    _topDb = topDb;
    _levels = LevelMap(_settings, topDb);
    return true;
}

bool WaveformPicture::setSong(bool plays) {
    return std::exchange(_song, plays) != plays && _settings.beatLines;
}

void WaveformPicture::setSize(Size size, double scale) {
    _size = size;
    _scale = scale > 0.0 ? scale : 1.0;
}

Colour WaveformPicture::labelColour(double alpha) const {
    return ui::mix(background(), alpha, Colour(colours()[ColorText] | 0xFF000000u));
}

Colour WaveformPicture::numberColour() const { return labelColour(0.9); }

Font WaveformPicture::font(ui::Weight weight) const {
    Font font{static_cast<double>(_settings.textSize), weight};
    font.tabularDigits = true;
    return font;
}

// --- Layout ---

void WaveformPicture::layout() {
    const double textHeight = std::ceil(Canvas::textSize("0", font()).h);
    _drawLevels = _settings.showLevels && _size.w >= 200.0 && _size.h >= 50.0;
    _drawTimes = _settings.showTimes && _size.w >= 200.0 && _size.h >= 120.0;

    const double labels = _drawLevels ? kLabelGap + std::ceil(Canvas::textSize("−12", font()).w) + kEdgeGap : 0.0;
    double right = std::floor(_size.w - rightInset(labels));
    _follows = _axis && _axis->pointsPerSecond > 0.0 && std::min(_axis->right, _size.w) >= kMinPlotWidth;
    if (_follows) {
        right = std::min(_axis->right, _size.w);
        // The Spectrogram may leave them less room.
        _drawLevels = _drawLevels && _size.w - right >= labels - kEdgeGap;
    }
    const double bottom = _drawTimes ? textHeight + 2.0 * kTimeRowPad : 0.0;
    _plot = {0.0, 0.0, std::max(0.0, right), std::max(0.0, std::floor(_size.h - bottom))};
    _rows = static_cast<int>(std::lround(_plot.h * _scale));
}

double WaveformPicture::pointsPerSecond() const { return _follows ? _axis->pointsPerSecond : _settings.scrollSpeed; }

int64_t WaveformPicture::columns() const { return std::llround(_plot.w * _scale); }

WaveformPicture::LaneRows WaveformPicture::laneRows(int lane) const {
    const int count = laneCount(_settings.channels);
    const int gap = count > 1 ? static_cast<int>(std::lround(kLaneGap * _scale)) : 0;
    LaneRows out;
    out.count = std::max(0, (_rows - gap) / count);
    out.first = lane * (_rows - out.count);   // the second one ends at the plot's end
    out.middle = out.first + out.count / 2.0;
    const double mark = _settings.markOver ? kMarkHeight * _scale : 0.0;
    out.half = std::max(0.0, out.count / 2.0 - mark - _scale);
    return out;
}

// --- The wave ---

WaveformPicture::Ink WaveformPicture::ink() const {
    Ink out;
    for (size_t i = 0; i < out.size(); ++i) out[i] = colours()[i] | 0xFF000000u;
    return out;
}

void WaveformPicture::drawTile(const WaveformStrip& strip, const WaveformStrip::Tile& tile, const Ink& ink, uint32_t* out) const {
    if (tile.taken == 0) {
        std::fill_n(out, static_cast<size_t>(WaveformStrip::kTileColumns) * static_cast<size_t>(_rows), ink[ColorBackground]);
    }
    for (int lane = 0; lane < laneCount(_settings.channels); ++lane) drawLane(strip, tile, lane, ink, out);
    drawSong(strip, tile, ink, out);
}

void WaveformPicture::drawSong(const WaveformStrip& strip, const WaveformStrip::Tile& tile, const Ink& ink, uint32_t* out) const {
    if (!_settings.beatLines) return;
    // A line is a point wide, from its column on.
    const int width = std::max(1, static_cast<int>(std::lround(_scale)));
    for (int c = tile.taken; c < tile.count; ++c) {
        double share = 0.0;
        for (int back = 0; back < width; ++back) {
            if (const Column* column = strip.column(tile.start + c - back)) share = std::max(share, ui::lineShare(column->line.kind));
        }
        if (share <= 0.0) continue;
        for (int row = 0; row < _rows; ++row) {
            uint32_t& pixel = out[static_cast<size_t>(row) * WaveformStrip::kTileColumns + static_cast<size_t>(c)];
            pixel = blend(pixel, ink[ColorText], share);
        }
    }
}

void WaveformPicture::drawLane(const WaveformStrip& strip, const WaveformStrip::Tile& tile, int index, const Ink& ink,
                               uint32_t* out) const {
    const LaneRows at = laneRows(index);
    if (at.half <= 0.0) return;
    constexpr auto stride = static_cast<size_t>(WaveformStrip::kTileColumns);
    const int markRows = static_cast<int>(std::lround(kMarkHeight * _scale));
    const int markColumns = static_cast<int>(std::lround(kMarkWidth * _scale));
    // Where full scale is, for what lies beyond.
    const double full = _levels.ofDb(0.0);
    const double fullTop = at.middle - full * at.half, fullBottom = at.middle + full * at.half;

    for (int c = tile.taken; c < tile.count; ++c) {
        const Column* column = strip.column(tile.start + c);
        if (!column) continue;
        const Lane& lane = column->lanes[index];
        float high = lane.max, low = lane.min;
        if (_settings.levelScale == ScaleDecibels) {
            // The peak, both ways: a column of a bass note holds only a part of
            // its wave, which would leave gaps here, where every part is tall.
            high = std::max(std::fabs(high), std::fabs(low));
            low = -high;
        }
        double top = at.middle - _levels(high) * at.half, bottom = at.middle - _levels(low) * at.half;
        // Silence is a line, a pixel thick.
        if (bottom - top < 1.0) {
            const double middle = (top + bottom) / 2.0;
            top = middle - 0.5;
            bottom = middle + 0.5;
        }
        const uint32_t colour = waveColour(lane, ink, _settings.colorMode);
        const int first = std::max(at.first, static_cast<int>(std::floor(top)));
        const int last = std::min(at.first + at.count, static_cast<int>(std::ceil(bottom)));

        // What the column is made of, from the back to the front.
        struct Shape {
            double top, bottom;
            uint32_t colour;
            double share;   // how much it covers of what is behind it
        };
        std::array<Shape, 1 + kBandCount> shapes;
        size_t count = 0;
        // A glow instead has a colour for every row.
        std::array<uint32_t, kGlowSteps> glow;
        double glowStep = 0.0;   // per row from the middle

        // Towards the background: of the lightest shades the white goes first.
        const auto lit = [&](uint32_t of, double at) { return shade(ink, of, at * _settings.brightness / 100.0); };

        if (_settings.fill == FillGlow) {
            for (size_t i = 0; i < kGlowSteps; ++i) glow[i] = lit(colour, glowShades()[i]);
            // The line of a quiet wave is not dimmed away.
            const double rms = std::max(_levels(lane.rms) * at.half, 1.0);
            glowStep = static_cast<double>(kGlowSteps - 1) / (kGlowReach * rms);
        } else if (_settings.fill == FillLayers) {
            shapes[count++] = {top, bottom, lit(colour, kOutlineShade), 1.0};
            for (size_t b = 0; b < kBandCount; ++b) {
                float bandHigh = lane.bandMax[b], bandLow = lane.bandMin[b];
                if (_settings.levelScale == ScaleDecibels) {
                    bandHigh = std::max(std::fabs(bandHigh), std::fabs(bandLow));
                    bandLow = -bandHigh;
                }
                // Within the wave, which the filters may take a band's peak beyond.
                // The lows are always there, for the line of a quiet wave.
                const double least = b == BandLow ? 0.5 : 0.0;
                const double bandTop = std::max(top, at.middle - std::max(_levels(bandHigh) * at.half, least));
                const double bandBottom = std::min(bottom, at.middle + std::max(-_levels(bandLow) * at.half, least));
                if (bandBottom <= bandTop) continue;
                shapes[count++] = {bandTop, bandBottom,
                                   _settings.colorMode == ColorBands ? lit(ink[static_cast<size_t>(ColorLow) + b], kBodyShade)
                                                                     : lit(colour, kLayerShade[b]),
                                   kLayerShare[b]};
            }
        } else {
            const double rms = _settings.showRms ? _levels(lane.rms) * at.half : at.count;
            // The line of a quiet wave is not dimmed away.
            const double bodyTop = std::max(top, at.middle - std::max(rms, 0.5));
            const double bodyBottom = std::min(bottom, at.middle + std::max(rms, 0.5));
            shapes[count++] = {top, bottom, lit(colour, kDimmedShade), 1.0};
            if (bodyBottom > bodyTop) shapes[count++] = {bodyTop, bodyBottom, lit(colour, kBodyShade), 1.0};
        }

        // Between two edges all rows are the same: what is there before is the
        // background everywhere.
        const auto nextEdge = [&](int row) {
            int next = last;
            const auto edge = [&](double y) {
                // The row it lies in, and the one after it.
                for (const int at : {static_cast<int>(std::floor(y)), static_cast<int>(std::floor(y)) + 1}) {
                    if (at > row) next = std::min(next, at);
                }
            };
            edge(top);
            edge(bottom);
            for (size_t i = 0; i < count; ++i) {
                edge(shapes[i].top);
                edge(shapes[i].bottom);
            }
            if (_settings.markOver) {
                edge(fullTop - 0.5);
                edge(fullBottom - 0.5);
            }
            return next;
        };
        for (int row = first, same = first; row < last; ++row) {
            uint32_t& pixel = out[static_cast<size_t>(row) * stride + static_cast<size_t>(c)];
            if (_settings.fill != FillGlow) {
                if (row < same) {
                    pixel = out[static_cast<size_t>(row - 1) * stride + static_cast<size_t>(c)];
                    continue;
                }
                same = nextEdge(row);
            }
            if (_settings.markOver && (row + 0.5 < fullTop || row + 0.5 > fullBottom)) {
                pixel = blend(pixel, ink[ColorOver], covered(row, top, bottom));
            } else if (_settings.fill == FillGlow) {
                const double step = std::min(std::fabs(row + 0.5 - at.middle) * glowStep, static_cast<double>(kGlowSteps - 1));
                pixel = blend(pixel, glow[static_cast<size_t>(step)], covered(row, top, bottom));
            } else {
                for (size_t i = 0; i < count; ++i) {
                    pixel = blend(pixel, shapes[i].colour, shapes[i].share * covered(row, shapes[i].top, shapes[i].bottom));
                }
            }
        }

        // Full scale reached here or just before: a mark wide enough to see.
        if (!_settings.markOver) continue;
        bool overHigh = false, overLow = false;
        for (int back = 0; back < markColumns; ++back) {
            if (const Column* near = strip.column(tile.start + c - back)) {
                overHigh |= near->lanes[index].overHigh;
                overLow |= near->lanes[index].overLow;
            }
        }
        const auto mark = [&](int from) {
            for (int row = std::max(from, at.first); row < std::min(from + markRows, at.first + at.count); ++row) {
                out[static_cast<size_t>(row) * stride + static_cast<size_t>(c)] = ink[ColorOver];
            }
        };
        if (overHigh) mark(at.first);
        if (overLow) mark(at.first + at.count - markRows);
    }
}

// --- Over the wave ---

void WaveformPicture::drawOverlay(Canvas& canvas, const WaveformStrip& strip, double phase, const Rect& toolbar) const {
    if (_plot.w < 1.0 || _plot.h < 1.0) return;
    drawTimes(canvas);
    for (int lane = 0; lane < laneCount(_settings.channels); ++lane) drawLevels(canvas, laneRows(lane));
    if (_settings.showNames) drawNames(canvas);
    if (_settings.autoGain && _settings.showAutoTag) {
        ui::drawCornerTag(canvas, "AUTO", _plot, labelColour(kLabelAlpha), background(), toolbar);
    }
    if (_probe) drawProbe(canvas, strip, phase);
}

// Lines a round time apart, counted back from the right edge: they stay while
// the wave moves past.
void WaveformPicture::drawTimes(Canvas& canvas) const {
    double step = 60.0;
    for (double s : {30.0, 10.0, 5.0, 2.0, 1.0, 0.5, 0.2, 0.1}) {
        if (s * pointsPerSecond() >= kMinTimeGap) step = s;
    }
    const ui::Stroke grid{withAlpha(Colour(colours()[ColorText]), _settings.gridOpacity / 100.0)};
    double free = _plot.maxX();   // labels end before this
    for (int i = 1;; ++i) {
        const double x = _plot.maxX() - i * step * pointsPerSecond();
        if (x < _plot.x) break;
        if (_settings.gridOpacity > 0 && !(_song && _settings.beatLines)) {
            canvas.moveTo({std::floor(x) + 0.5, _plot.y});
            canvas.lineTo({std::floor(x) + 0.5, _plot.maxY()});
            canvas.stroke(grid);
        }
        if (!_drawTimes) continue;
        const std::string text = ui::numberText(-i * step, step < 1.0 ? 1 : 0) + " s";
        const double width = Canvas::textSize(text, font()).w;
        const double left = std::max(_plot.x, x - width / 2.0);
        if (left + width > free) continue;
        free = left - kLabelGap;
        canvas.drawText(text, {left, _plot.maxY() + kTimeRowPad}, font(), labelColour(kLabelAlpha));
    }
}

// Levels worth a line, the most useful first: a lane has room for a few only.
std::vector<int> WaveformPicture::gridLevels() const {
    if (_settings.levelScale == ScaleLinear) {
        // Every step of the top, manual or automatic, is one of 3 dB.
        const int top = 3 * static_cast<int>(std::floor((_topDb + 0.05) / 3.0));
        return {top, top - 6, top - 12, top - 3};
    }
    std::vector<int> out;
    const int top = static_cast<int>(std::lround(_topDb));
    if (std::fabs(_topDb - top) < 0.05) out.push_back(top);   // not on its way to another
    for (int step : {20, 10}) {
        for (int db = 0; db > _topDb - _settings.rangeDb; db -= step) {
            if (db < _topDb && std::find(out.begin(), out.end(), db) == out.end()) out.push_back(db);
        }
    }
    return out;
}

void WaveformPicture::drawLevels(Canvas& canvas, const LaneRows& lane) const {
    if (lane.half <= 0.0) return;
    const double textHeight = Canvas::textSize("0", font()).h;
    const double top = _plot.y + lane.first / _scale, bottom = top + lane.count / _scale;
    const Colour line = withAlpha(Colour(colours()[ColorText]), _settings.gridOpacity / 100.0);
    std::vector<double> taken;
    const auto level = [&](double height, const std::string& text) {
        const double y = yAt(lane, height);
        const double at = std::clamp(y - textHeight / 2.0, top, std::max(top, bottom - textHeight));
        if (std::any_of(taken.begin(), taken.end(), [&](double t) { return std::fabs(t - at) < textHeight; })) return;
        taken.push_back(at);
        if (_settings.gridOpacity > 0) {
            canvas.moveTo({_plot.x, std::floor(y) + 0.5});
            canvas.lineTo({_plot.maxX(), std::floor(y) + 0.5});
            canvas.stroke({line});
        }
        if (_drawLevels && !text.empty()) {
            canvas.drawText(text, {_plot.maxX() + kLabelGap, at}, font(), labelColour(kLabelAlpha));
        }
    };
    for (int db : gridLevels()) {
        for (double side : {1.0, -1.0}) level(side * _levels.ofDb(db), (db > 0 ? "+" : "") + ui::numberText(db, 0));
    }
}

void WaveformPicture::drawNames(Canvas& canvas) const {
    const Font bold = font(ui::Weight::Semibold);
    for (int i = 0; i < laneCount(_settings.channels); ++i) {
        const LaneRows lane = laneRows(i);
        const std::string name = laneName(_settings.channels, i);
        const Size size = Canvas::textSize(name, bold);
        if (lane.count / _scale < size.h + 8.0) continue;
        Point at{_plot.x + 8.0, _plot.y + lane.first / _scale + 5.0};
        // The bars' numbers pass along the top edge: below them, where there is room.
        if (i == 0 && showsSong()) {
            const double below = ui::kBarNumberGap + ui::barNumberSize("0", numberFont()).h + 2.0;
            if (lane.count / _scale >= below + size.h + 3.0) at.y = _plot.y + below;
        }
        // On a backing, to be read over a loud wave.
        canvas.addRoundedRect(Rect{at.x, at.y, size.w, size.h}.inset(-3.0, 0.0), 2.0);
        canvas.fill(withAlpha(background(), 0.7));
        canvas.drawText(name, at, bold, labelColour(kLabelAlpha));
    }
}

// A line through the wave under the mouse and how loud it peaked there.
void WaveformPicture::drawProbe(Canvas& canvas, const WaveformStrip& strip, double phase) const {
    const double x = std::clamp(_probe->x, _plot.x, _plot.maxX() - 1.0);
    const Colour accent = colours()[ColorWave] | 0xFF000000u;
    for (const ui::Stroke& stroke : {ui::Stroke{withAlpha(background(), 0.55), 3.0}, ui::Stroke{accent}}) {
        canvas.moveTo({std::floor(x) + 0.5, _plot.y});
        canvas.lineTo({std::floor(x) + 0.5, _plot.maxY()});
        canvas.stroke(stroke);
    }

    const double back = _plot.maxX() - x;
    const auto index = strip.end() - 1 - static_cast<int64_t>(std::floor(std::max(0.0, back * _scale - phase)));
    const Column* column = strip.column(index);
    const Font medium = font(ui::Weight::Medium);
    const Colour ink = ui::inkOn(background());
    std::vector<ui::TextRun> text{{ui::numberText(-back / pointsPerSecond(), 2) + " s", medium, ink}};
    for (int i = 0; column && i < laneCount(_settings.channels); ++i) {
        const Lane& lane = column->lanes[i];
        const double peak = std::max(std::fabs(lane.min), std::fabs(lane.max));
        text.push_back({std::string("   ") + laneName(_settings.channels, i) + " ", medium, accent});
        text.push_back({peak > 1e-6 ? ui::numberText(20.0 * std::log10(peak), 1) + " dB" : "−∞ dB", medium, ink});
    }

    // Beside the mouse, inside the view.
    const Size size = Canvas::textSize(text);
    constexpr double kPadX = 8.0, kPadY = 4.0, kOff = 10.0;
    const double w = std::ceil(size.w) + 2.0 * kPadX, h = std::ceil(size.h) + 2.0 * kPadY;
    double left = _probe->x + kOff, top = _probe->y - kOff - h;
    if (left + w > _size.w) left = _probe->x - kOff - w;
    if (top < 0.0) top = _probe->y + kOff;
    left = std::max(0.0, std::min(left, _size.w - w));
    top = std::max(0.0, std::min(top, _size.h - h));
    canvas.addRoundedRect({left, top, w, h}, 5.0);
    canvas.fill(withAlpha(background(), 0.92));
    canvas.addRoundedRect({left, top, w, h}, 5.0);
    canvas.stroke({withAlpha(accent, 0.5)});
    canvas.drawText(text, {left + kPadX, top + kPadY});
}

} // namespace kathos::waveform
