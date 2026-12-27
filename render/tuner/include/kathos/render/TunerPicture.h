//
//  TunerPicture.h
//  kathos-render
//
//  Kathos Tuner's picture: a needle over an arc of cents with the note and its
//  readouts, and the pitch over time. In two parts, for a view to keep the
//  still one while the live one moves. Plain C++, the same on every system.
//

#pragma once

#include "kathos/render/Canvas.h"

#include <kathos/tuner/TunerEngine.h>
#include <kathos/tuner/TunerScale.h>
#include <kathos/tuner/TunerSettings.h>

#include <cstdint>
#include <optional>

namespace kathos::tuner {

// A Spectrogram's time axis to line the history up with: the plot's left and
// right edges in this picture's coordinates, and its speed.
struct TimeAxis {
    double left = 0, right = 0;
    double pointsPerSecond = 0;

    bool operator==(const TimeAxis&) const = default;
};

struct TunerLayout;   // where everything goes (TunerPicture.cpp)

class TunerPicture {
public:
    // What the picture is of. `colours`: the settings' light or dark ones
    // (kColorCount).
    struct Frame {
        ui::Size size;
        const TunerSettings& settings;
        const uint32_t* colours;
        std::optional<TimeAxis> axis;
    };

    // Before a frame is drawn. Returns whether the still part changed, as the
    // history's range follows the notes last drawn in it.
    bool update(const TunerSettings& settings, const TunerEngine& engine);

    // The background, scales, grid and labels, which only change with the
    // frame and with update().
    void drawStill(ui::Canvas& canvas, const Frame& frame) const;
    // Over it, what the engine holds: the needle, the note and the line.
    // `toolbar` is where the editor's hover toolbar is, empty while hidden.
    void drawLive(ui::Canvas& canvas, const Frame& frame, const TunerEngine& engine, const ui::Rect& toolbar);

    // Seconds the history shows across its width.
    double historySeconds(const Frame& frame) const;
    // A click at `p` is on the LINEAR / FINE tag, if one was drawn last.
    bool onScaleTag(ui::Point p) const { return !_scaleTag.empty() && _scaleTag.inset(-3, -3).contains(p); }

private:
    TunerLayout layout(const Frame& frame) const;
    void drawNeedle(ui::Canvas& canvas, const Frame& frame, const TunerLayout& L, const Snapshot& snap);
    void drawHistory(ui::Canvas& canvas, const Frame& frame, const TunerLayout& L, const TunerEngine& engine, double now);

    HistoryRange _historyRange;
    bool _needleTuned = false;   // in tune, with hysteresis
    bool _drawnBeyond = false;   // a note drawn in the history settled beyond +-50 (as last drawn)
    ui::Rect _scaleTag;
};

} // namespace kathos::tuner
