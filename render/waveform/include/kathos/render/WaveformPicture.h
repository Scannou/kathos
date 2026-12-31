//
//  WaveformPicture.h
//  kathos-render
//
//  Kathos Waveform's picture: where the plot and its lanes are, the pixels of the
//  scrolling wave (WaveformStrip), and over it the grid, the labels and the
//  readout under the mouse. Plain C++, the same on every system.
//

#pragma once

#include "kathos/render/Canvas.h"
#include "kathos/render/TimeAxis.h"
#include "kathos/render/WaveformStrip.h"

#include <kathos/waveform/WaveformSettings.h>

#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace kathos::waveform {

class WaveformPicture {
public:
    // Room to leave right of the plot when the picture itself needs `natural`:
    // more in a Suite column, where the plots end at the same x.
    std::function<double(double natural)> rightInset = [](double natural) { return natural; };

    // After these, layout() again.
    void applySettings(const WaveformSettings& settings);
    // `scale`: pixels per point.
    void setSize(ui::Size size, double scale);
    // The Spectrogram's to line up with, or none.
    void setTimeAxis(const std::optional<ui::TimeAxis>& axis) { _axis = axis; }
    void layout();

    void setAppearance(bool dark) { _dark = dark; }
    // The level at a lane's edge while auto gain moves it (the settings' Top level
    // otherwise). Returns whether the wave changed, all of it.
    bool setTopDb(double topDb);
    // The host plays a song: its bars take the place of the lines a round time
    // apart. Returns whether that changes something.
    bool setSong(bool plays);
    // The mouse button is held there, or nowhere.
    void setProbe(std::optional<ui::Point> at) { _probe = at; }
    bool probing() const { return _probe.has_value(); }

    const WaveformSettings& settings() const { return _settings; }
    const ui::Rect& plot() const { return _plot; }
    // Width right of the plot.
    double insetRight() const { return _size.w > _plot.maxX() ? _size.w - _plot.maxX() : 0.0; }
    ui::Colour background() const { return colours()[ColorBackground] | 0xFF000000u; }

    // The time axis's speed and delay (see ui::TimeAxis): the Spectrogram's when
    // lined up with one.
    double pointsPerSecond() const;
    double secondsShown() const { return _plot.w / pointsPerSecond(); }
    // Where the plot ends short of that one's, the wave is as far behind as the
    // Spectrogram is there.
    double delay() const {
        return _follows ? _axis->delay + (_axis->right - _plot.maxX()) / _axis->pointsPerSecond : 0.0;
    }
    // The plot in pixels: columns along the time axis and rows down.
    int64_t columns() const;
    int rows() const { return _rows; }

    // The colours the wave is drawn with, opaque, by ColorIndex: in Display P3
    // as the settings have them, or as the caller has matched them to what the
    // tiles are shown in.
    using Ink = std::array<uint32_t, kColorCount>;
    Ink ink() const;

    // The tile's pixels from the top left, kTileColumns wide and rows() high,
    // 0xFFRRGGBB in the terms of `ink`: the columns it has beyond those taken
    // already. Before the first, all of `out` becomes the background, as the
    // columns to come stay.
    void drawTile(const WaveformStrip& strip, const WaveformStrip::Tile& tile, const Ink& ink, uint32_t* out) const;

    // Over the scrolling wave. `phase` as for WaveformStrip::from(); `toolbar` is
    // where the editor's hover toolbar is, empty while hidden.
    void drawOverlay(ui::Canvas& canvas, const WaveformStrip& strip, double phase, const ui::Rect& toolbar) const;

    // Its lines show, with the numbers of its bars.
    bool showsSong() const { return _settings.beatLines; }
    ui::Font numberFont() const { return font(); }
    ui::Colour numberColour() const;

private:
    // A lane in pixels from the plot's top: its rows, and the middle and half the
    // height of the wave in it.
    struct LaneRows {
        int first = 0, count = 0;
        double middle = 0.0, half = 0.0;
    };
    LaneRows laneRows(int lane) const;
    // In points, for a height as LevelMap has it.
    double yAt(const LaneRows& lane, double height) const { return _plot.y + (lane.middle - height * lane.half) / _scale; }

    const uint32_t* colours() const { return _dark ? _settings.dark : _settings.light; }
    ui::Colour labelColour(double alpha) const;
    ui::Font font(ui::Weight weight = ui::Weight::Regular) const;
    std::vector<int> gridLevels() const;

    // The song's lines in the tile's new columns.
    void drawSong(const WaveformStrip& strip, const WaveformStrip::Tile& tile, const Ink& ink, uint32_t* out) const;
    void drawLane(const WaveformStrip& strip, const WaveformStrip::Tile& tile, int lane, const Ink& ink, uint32_t* out) const;
    void drawTimes(ui::Canvas& canvas) const;
    void drawLevels(ui::Canvas& canvas, const LaneRows& lane) const;
    void drawNames(ui::Canvas& canvas) const;
    void drawProbe(ui::Canvas& canvas, const WaveformStrip& strip, double phase) const;

    WaveformSettings _settings;
    double _topDb = 0.0;
    LevelMap _levels;
    bool _dark = true;
    bool _song = false;
    ui::Size _size;
    double _scale = 1.0;
    std::optional<ui::TimeAxis> _axis;

    ui::Rect _plot;
    int _rows = 0;
    bool _follows = false;   // the plot lines up with _axis
    bool _drawLevels = false, _drawTimes = false;

    std::optional<ui::Point> _probe;
};

} // namespace kathos::waveform
