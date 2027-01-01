//
//  MeterPicture.h
//  kathos-render (ported from foo_jl_levelmeter_mac MeterRenderer.h)
//
//  Kathos Meter's picture: bars and figures, or needles on analog faces. In
//  parts, for a view to keep the still ones while the live one moves. Plain
//  C++, the same on every system.
//

#pragma once

#include "kathos/render/Canvas.h"

#include <kathos/meter/DisplaySettings.h>
#include <kathos/meter/MeterEngine.h>
#include <kathos/meter/MeterLayout.h>

#include <optional>

namespace kathos::meter {

// Which part of the meter a click landed on.
enum class HitArea {
    None,
    Peaks,      // readouts, clip lights, level bars: reset maxima
    Loudness,   // loudness bars and figures: reset the measurement
    Reset,      // reset button: the measurement and the clip lights
};

// What a draw call covers. Static is what only changes with the settings or
// the size (background, scales, names); Live is the rest, drawn over it.
// Overlay is drawn over Live and also only changes with the settings or the
// size: the analog pivot housing, glass glare and window shadow sit above
// the needles.
enum class Pass {
    Static,
    Live,
    Overlay,
};

class MeterPicture {
public:
    void draw(ui::Canvas &canvas, ui::Size size, const DisplaySettings &s, const Snapshot &snap, Pass pass);

    // What a click at `p` would reset (uses the last layout drawn).
    HitArea hitTest(ui::Point p) const;

    // Where the divider before the figures can be taken, empty without one, and
    // how wide they are and can be, or how high in a vertical panel (in the last
    // layout drawn).
    ui::Rect dividerArea() const;
    bool vertical() const { return _layout.vertical; }
    double figuresSize() const { return _layout.figuresSize; }
    double minFiguresSize() const { return _layout.minFiguresSize; }
    double maxFiguresSize() const { return _layout.maxFiguresSize; }

    // The loudness trace, empty without one. With the mouse over it its name
    // gives way to the loudness there.
    ui::Rect historyArea() const;
    void setMouse(std::optional<double> x) { _mouseX = x; }

private:
    void drawDigital(ui::Canvas &canvas, const DisplaySettings &s, const Snapshot &snap, Pass pass);
    void drawAnalog(ui::Canvas &canvas, const DisplaySettings &s, const Snapshot &snap, Pass pass);

    meter_layout::Result _layout;
    std::optional<double> _mouseX;   // over the trace
    bool _analog = false;
    ui::Size _size;
};

} // namespace kathos::meter
