//
//  MeterView.h
//  kathos-render (ported from foo_jl_levelmeter_mac LevelMeterView.h)
//
//  Kathos Meter's picture (MeterPicture.h) in a view: shows a Snapshot; the
//  editor runs the measurement. Plain C++.
//

#pragma once

#include "kathos/render/MeterPicture.h"
#include "kathos/render/PictureView.h"

#include <kathos/meter/DisplaySettings.h>
#include <kathos/meter/MeterEngine.h>
#include <kathos/meter/MeterSettings.h>

#include <functional>

namespace kathos::meter {

class MeterView final : private ui::LayeredPicture {
public:
    explicit MeterView(ui::Size size)
        : _view(*this, size, {.overlay = true, .mouse = ui::PictureView::Mouse::Owned, .hover = true}) {}

    // Apply display settings (the colors follow the appearance).
    void applySettings(const MeterSettings& settings);
    // Show a new set of readings.
    void showSnapshot(const Snapshot& snapshot);

    // A click on the level bars, readouts, clip lights or an analog face.
    std::function<void()> onResetPeaks;
    // A click on the loudness bars or figures.
    std::function<void()> onResetLoudness;
    // The divider before the figures was dragged: their new width in points, or
    // height when vertical().
    std::function<void(int)> onFiguresSize;
    // The bars stand, with the figures below them.
    bool vertical() const { return _picture.vertical(); }

    void* native() const { return _view.native(); }

private:
    // The background, scales and names; the readings; and over the needles
    // what the analog faces draw there (pivot, glass, window shadow).
    // Redrawing the scale text every frame cost more main-thread time than
    // the readings themselves.
    void drawStill(ui::Canvas& canvas, ui::Size size, bool dark) override;
    void drawLive(ui::Canvas& canvas, ui::Size size, bool dark) override;
    void drawOverlay(ui::Canvas& canvas, ui::Size size, bool dark) override;
    bool press(ui::Point at) override;
    ui::Rect dragArea() const override { return _picture.dividerArea(); }
    bool dragsUpDown() const override { return vertical(); }
    std::pair<double, double> dragRange() const override;
    void drag(ui::Point at) override;
    void hover(std::optional<ui::Point> at) override;

    const DisplaySettings& displayFor(bool dark) const { return dark ? _dark : _light; }
    bool mono() const { return _snapshot.channels == 1; }
    bool looksLike(const Snapshot& a, const Snapshot& b) const;

    MeterPicture _picture;
    DisplaySettings _light = displaySettings({}, false), _dark = displaySettings({}, true);
    Snapshot _snapshot;
    bool _overTrace = false;
    double _takenAt = 0.0, _takenSize = 0.0;   // the mouse and the figures when the divider was taken
    ui::PictureView _view;
};

} // namespace kathos::meter
