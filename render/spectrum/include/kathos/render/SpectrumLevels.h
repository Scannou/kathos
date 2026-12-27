//
//  SpectrumLevels.h
//  kathos-render
//
//  The moving part of Kathos Analyzer's picture: the curves or bars with their
//  shadow, peaks and LED segments, onto the canvas or to the graphics card.
//  Plain C++. y grows upwards.
//

#pragma once

#include "kathos/render/Canvas.h"
#include "kathos/render/SpectrumTrace.h"

#include <kathos/spectrum/SpectrumSettings.h>

#include <array>
#include <cstddef>
#include <vector>

namespace kathos::spectrum {

// Where the plot is. Frequency runs along one axis, magnitude along the
// other, depending on the orientation.
struct SpectrumPlot {
    bool vertical = false;
    double x = 0, y = 0;       // left, bottom
    double freq = 0, mag = 0;  // length along each axis

    ui::Rect rect() const { return {x, y, vertical ? mag : freq, vertical ? freq : mag}; }
    // A frequency fraction and a magnitude, both 0..1.
    ui::Point at(double f, double m) const {
        return vertical ? ui::Point{x + m * mag, y + f * freq} : ui::Point{x + f * freq, y + m * mag};
    }
    // `length` along the frequency axis from `from` on, `size` along the
    // magnitude axis from `base` on.
    ui::Rect box(double from, double length, double base, double size) const {
        return vertical ? ui::Rect{x + base, y + from, size, length} : ui::Rect{x + from, y + base, length, size};
    }
};

// What the analyzer measured, 0..1 per band.
struct SpectrumValues {
    std::vector<float> bars, shadow, peaks;
    std::vector<float> side;   // Mid + side mode only
};

// The live curve is the strong line; peak hold a thin, faded one in the same
// colour. The legend shows both.
constexpr double kLiveLineWidth = 1.75;
constexpr double kPeakLineWidth = 1.0;
constexpr double kPeakLineAlpha = 0.45;

class SpectrumLevels {
public:
    struct Frame {
        const SpectrumPlot& plot;
        const SpectrumValues& values;
        const SpectrumSettings& settings;
        ui::Colour colour;   // the theme's, for the level
        bool dark;           // the appearance
        double scale;        // pixels per point
        double now;          // seconds, on a clock that only runs forwards
    };

    void draw(ui::Canvas& canvas, const Frame& frame);
    void draw(ui::SpectrumTrace& trace, const Frame& frame);

    // LED segments still glow: draw on, new levels or not.
    bool glowing() const { return _glowing; }

    class Shapes;   // what both ways to draw have in common (SpectrumLevels.cpp)

private:
    void draw(Shapes& shapes, const Frame& frame);
    void drawBars(Shapes& shapes, const Frame& frame);
    void drawAfterglow(Shapes& shapes, const Frame& frame, double pitch, const std::vector<ui::Rect>& slots,
                       const std::vector<double>& levels);

    static constexpr int kGlowLevels = 8;   // brightness steps the afterglow fades out in
    std::vector<double> _litAt;             // when each segment of each bar was last lit
    size_t _litBars = 0, _litSegments = 0;  // the grid _litAt is laid out for
    bool _glowing = false;
    std::array<std::vector<ui::Rect>, kGlowLevels> _glowRects;   // per brightness step, reused
};

} // namespace kathos::spectrum
