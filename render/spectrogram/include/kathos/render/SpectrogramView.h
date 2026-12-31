//
//  SpectrogramView.h
//  kathos-render (ported from foo_jl_spectrogram_mac SpectrogramView.h)
//
//  Kathos Spectrogram's view: columns of color-mapped levels enter at one edge
//  and move across the plot (SpectrogramStrip.h). Frequency axis, gridlines
//  and the dB color scale are drawn on top (SpectrogramPicture.h). Click and
//  hold to read the frequency and note under the cursor. Plain C++, one
//  implementation per system, chosen by the build. Main thread only.
//

#pragma once

#include "kathos/render/Canvas.h"

#include <kathos/core/SongTimeline.h>
#include <kathos/spectrogram/SpectrogramSettings.h>

#include <memory>

namespace kathos::spectrogram {

class SpectrogramView {
public:
    explicit SpectrogramView(ui::Size size);
    ~SpectrogramView();
    SpectrogramView(const SpectrogramView&) = delete;
    SpectrogramView& operator=(const SpectrogramView&) = delete;

    // Apply display settings (colormap, axis, scale, layout). Another
    // frequency mapping or layout clears the picture.
    void applySettings(const SpectrogramSettings& settings);
    // Level of the brightest color while auto gain moves it (the settings' Top
    // level otherwise): for the dB scale. Columns already drawn keep their
    // colors.
    void setTopDb(double topDb);

    // How far the sound a column shows lies behind the column's time, in seconds:
    // for a panel that lines its own time axis up with this one.
    void setDelay(double seconds);

    // Pixel rows each column must have: the plot's length along the frequency
    // axis in device pixels. Held at the previous value while a resize is in
    // progress (the existing image stretches meanwhile), so call this every
    // frame.
    int plotRows();
    // Columns per point of travel (the backing scale factor).
    double columnsPerPoint() const;
    // Width of the labels right of the plot (frequency axis, dB scale).
    double plotInsetRight() const;

    // Add one column at the edge where new audio enters. `levels` holds `rows`
    // values in 0..1, highest frequency first. Call flush() once per frame
    // afterwards.
    // `line`: of the host's song.
    void appendColumn(const float* levels, int rows, const BeatLines::Line& line = {});
    // Put the columns appended since the last flush on screen, shifted by
    // `phase` columns (0..1): how far time has moved past the newest column.
    // Call every frame, also when no column was added, for even motion.
    void flush(double phase);

    // The system's view, for EditorShell.
    void* native() const;

private:
    struct Native;
    std::unique_ptr<Native> _native;
};

} // namespace kathos::spectrogram
