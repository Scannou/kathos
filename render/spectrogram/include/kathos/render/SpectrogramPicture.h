//
//  SpectrogramPicture.h
//  kathos-render
//
//  What lies round and over Kathos Spectrogram's scrolling picture
//  (SpectrogramStrip): where the plot is, the frequency axis, the color scale,
//  the AUTO tag and the readout under the mouse. Plain C++, the same on every
//  system. y grows upwards.
//

#pragma once

#include "kathos/render/Canvas.h"
#include "kathos/render/ColourMix.h"

#include <kathos/spectrogram/SpectrogramSettings.h>

#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace kathos::spectrogram {

class SpectrogramPicture {
public:
    // Room to leave right of the plot when the picture itself needs `natural`:
    // more in a Suite column, where the plots end at the same x.
    std::function<double(double natural)> rightInset = [](double natural) { return natural; };

    // After these, layout() again.
    void applySettings(const SpectrogramSettings& settings);
    void setSize(ui::Size size) { _size = size; }
    void layout();

    void setAppearance(bool dark) { _dark = dark; }
    // Returns whether the picture changed.
    bool setTopDb(double topDb);
    // The mouse button is held there, or nowhere.
    void setProbe(std::optional<ui::Point> at) { _probe = at; }
    bool probing() const { return _probe.has_value(); }

    const SpectrogramSettings& settings() const { return _settings; }
    // The colours of the levels (kLutSize), in Display P3 or sRGB
    // (isDisplayP3Map).
    const uint32_t* lut() const { return _lut; }

    bool horizontal() const { return _settings.orientation == OrientationHorizontal; }
    const ui::Rect& plot() const { return _plot; }
    // The plot along the frequency axis and along the time axis.
    double frequencyLength() const { return horizontal() ? _plot.w : _plot.h; }
    double timeLength() const { return horizontal() ? _plot.h : _plot.w; }
    // Width right of the plot.
    double insetRight() const { return _size.w > _plot.maxX() ? _size.w - _plot.maxX() : 0.0; }

    // The panel round the plot takes this, not the colormap's floor: some
    // colormaps start at a strong color (Viridis: purple).
    ui::Colour background() const { return panel().background; }

    // The song's lines, in the colours of the tiles: black or white, whichever
    // stands out from silence; and the numbers of its bars, which stand on the
    // picture, not on the panel.
    uint32_t songInk() const;
    ui::Font numberFont() const { return freqFont(ui::Weight::Regular); }
    ui::Colour numberColour() const { return ui::mix(numberBackground(), 0.9, ui::Colour(songInk())); }
    ui::Colour numberBackground() const { return lutColour(_lut[0]); }

    // Over the scrolling picture. `toolbar` is where the editor's hover
    // toolbar is, empty while hidden.
    void drawOverlay(ui::Canvas& canvas, const ui::Rect& toolbar) const;

private:
    using DbLabels = std::vector<std::pair<int, std::string>>;   // level and text, top first

    const PanelColors& panel() const { return _dark ? _settings.dark : _settings.light; }
    ui::Colour labelColour(double strength) const;
    ui::Font freqFont(ui::Weight weight) const;
    ui::Font dbFont() const;
    ui::Colour lutColour(uint32_t entry) const;

    double axisColumn() const;
    double axisRow() const;
    DbLabels dbLabels(double top, double height) const;
    std::vector<double> labelFrequencies(double gap) const;
    // The middle of a one-pixel line across the plot, that far along the
    // frequency axis, on whole points.
    double lineAt(double along) const;
    void strokeAcross(ui::Canvas& canvas, double at, const ui::Stroke& stroke) const;

    void drawFrequencyAxis(ui::Canvas& canvas) const;
    void drawLegend(ui::Canvas& canvas) const;
    void drawProbe(ui::Canvas& canvas) const;

    SpectrogramSettings _settings;
    uint32_t _lut[kLutSize] = {};
    bool _dark = true;
    ui::Size _size;
    double _topDb = 0.0;

    ui::Rect _plot;
    bool _drawAxis = false, _drawLegend = false;
    double _axisWidth = 0;     // gap plus frequency labels (vertical: right of the plot)
    double _axisHeight = 0;    // gap plus frequency labels (horizontal: below the plot)
    DbLabels _dbLabels;

    std::optional<ui::Point> _probe;
};

} // namespace kathos::spectrogram
