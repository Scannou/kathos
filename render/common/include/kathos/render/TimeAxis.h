//
//  TimeAxis.h
//  kathos-render
//

#pragma once

namespace kathos::ui {

// Another plot's time axis to line one's own up with (the Spectrogram's, in
// Kathos Suite): the plot's left and right edges in the coordinates of the
// view that lines up, and its speed.
struct TimeAxis {
    double left = 0, right = 0;
    double pointsPerSecond = 0;
    double delay = 0;   // seconds the sound at the right edge lies behind the newest audio

    bool operator==(const TimeAxis&) const = default;
};

} // namespace kathos::ui
