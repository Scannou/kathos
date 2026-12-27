//
//  SpectrumPicture.h
//  kathos-render
//
//  Kathos Analyzer's picture: the grid with its labels, the levels over it
//  (SpectrumLevels), and over those the legend, the AUTO tag and the readout
//  under the mouse. In parts, for a view to keep the still ones. Plain C++,
//  the same on every system. y grows upwards.
//

#pragma once

#include "kathos/render/Canvas.h"
#include "kathos/render/SpectrumLevels.h"
#include "kathos/render/SpectrumTrace.h"

#include <kathos/spectrum/SpectrumSettings.h>

#include <cstddef>
#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace kathos::spectrum {

class SpectrumPicture {
public:
    // Room to leave right of the plot when the picture itself needs `natural`:
    // more in a Suite column, where the plots end at the same x.
    std::function<double(double natural)> rightInset = [](double natural) { return natural; };

    // --- What it shows. After any of these but setLevels() and setMouse(),
    // all of it has to be drawn again. ---

    void applySettings(const SpectrumSettings& settings);
    // `hint`: the colour of the plugin's name before there is a level.
    void setAppearance(bool dark, ui::Colour hint);
    void setSize(ui::Size size);
    // The analyzer stops at half the sample rate, and so do the grid, the
    // labels and the readout. These two return whether anything changed.
    bool setSampleRate(double rate);
    bool setTopDb(double topDb);
    // Text widths or rightInset may have changed.
    void layoutAgain();

    enum class Change { Nothing, Levels, Everything };
    // `count` levels each, 0..1; `side` null unless it is shown.
    Change setLevels(const float* bars, const float* shadow, const float* peaks, const float* side, size_t count);

    // The mouse is there, or nowhere over the picture.
    void setMouse(std::optional<ui::Point> at) { _mouse = at; }
    bool hasMouse() const { return _mouse.has_value(); }
    // It came or went: the readout starts afresh.
    void resetReadout();

    // --- Drawing, back to front. `now` in seconds, on a clock that only runs
    // forwards. ---

    void drawStill(ui::Canvas& canvas);
    // Either way; `scale` is pixels per point.
    void drawLevels(ui::Canvas& canvas, double scale, double now);
    void drawLevels(ui::SpectrumTrace& trace, double scale, double now);
    // `toolbar` is where the editor's hover toolbar is, empty while hidden.
    void drawOverlay(ui::Canvas& canvas, const ui::Rect& toolbar, double now);

    // --- What the view asks. ---

    // The plot, to be drawn in; null while there are no levels or no room.
    const SpectrumPlot* plot();
    // LED segments still glow: draw on, new levels or not.
    bool glowing() const { return _levels.glowing(); }
    // Width right of the plot.
    double insetRight() const;
    // The band count that follows the size (SpectrumSettings::viewSizedBars).
    int autoBarCount();

private:
    struct Axes {
        double length = 0;           // of the plot, along the frequency axis
        bool db = false, freq = false;   // their labels are shown
    };
    using DbGuides = std::vector<std::pair<int, std::string>>;

    const SpectrumColors& colours() const { return _dark ? _settings.dark : _settings.light; }
    ui::Colour labelColour(double strength) const;
    ui::Font labelFont(ui::Weight weight = ui::Weight::Regular) const;

    void updateFrequencyRange();
    double fractionOf(double hz) const;
    double hzAt(double fraction) const;

    Axes axes();
    void layout();
    double dbThick() const;
    double freqThick() const;
    double dbColumnWidth();
    DbGuides dbGuides(double top) const;
    SpectrumLevels::Frame frame(double scale, double now) const;

    void drawDbGuides(ui::Canvas& canvas);
    void drawFreqAxis(ui::Canvas& canvas);
    std::vector<double> freqAxisTicks() const;
    void makeBarLabels();
    void layoutBarLabels(double length, double cross);
    void drawBarLabels(ui::Canvas& canvas);
    void drawLegend(ui::Canvas& canvas);
    void drawReadout(ui::Canvas& canvas, double now);
    double levelAt(double fraction) const;
    double heldLevel(double live, double fraction, double now);

    SpectrumSettings _settings;
    bool _dark = true;
    ui::Colour _hint;
    ui::Size _size;
    double _sampleRate = 0.0;    // of the audio shown; 0 until known
    double _topDb = 0.0;         // level at the top of the plot
    SpectrumValues _values;
    SpectrumLevels _levels;

    // The frequencies shown: the settings', limited to half the sample rate
    // (1/3-octave bars: the bands' outer edges).
    double _minHz = 20.0, _maxHz = 20000.0;
    int _freqScale = FreqScaleLog;
    int _thirdOctaveFirst = -1;  // 1/3-octave bars: first band's index into kThirdOctaveNames; else -1

    bool _layoutKnown = false;
    bool _plotVisible = false;   // there are levels, and room to draw them
    SpectrumPlot _plot;
    Axes _axes;
    double _dbColumn = -1.0;     // dbColumnWidth, measured; < 0: not yet

    // Per-bar frequency labels (bars mode), kept per bar count; the lanes
    // follow the plot's length.
    struct BarLabels {
        std::vector<std::string> text;
        double maxWidth = 0, height = 0;
        size_t lanes = 1;        // 1 or 2 staggered rows/columns
        size_t stride = 1;       // label every Nth bar
        double laneSize = 0;     // row height (horizontal) or column width (vertical)
    };
    BarLabels _barLabels;

    // Under the mouse. The level holds still: it rises at once, stays, then
    // glides down, so it can be read while the music moves. Starts again when
    // the mouse goes to another frequency.
    std::optional<ui::Point> _mouse;
    struct Readout {
        bool held = false;       // the rest is valid
        double fraction = 0;     // the frequency it holds for
        double level = 0;        // 0..1
        double roseAt = 0;       // when it last rose
        double drawnAt = 0;      // the last frame it was drawn
        double width = 0;        // the box only grows while hovering, so it does not twitch
    };
    Readout _readout;
};

} // namespace kathos::spectrum
