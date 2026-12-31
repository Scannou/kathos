//
//  WaveformView.h
//  kathos-render
//
//  Kathos Waveform's view: columns of the wave enter at the right and move left
//  (WaveformStrip.h), under a grid and labels (WaveformPicture.h). Click and
//  hold to read the time and the peak under the cursor. Plain C++, one
//  implementation per system, chosen by the build. Main thread only.
//

#pragma once

#include "kathos/render/Canvas.h"

#include <kathos/waveform/WaveformEngine.h>
#include <kathos/waveform/WaveformSettings.h>

#include <memory>

namespace kathos::waveform {

class WaveformView {
public:
    explicit WaveformView(ui::Size size);
    ~WaveformView();
    WaveformView(const WaveformView&) = delete;
    WaveformView& operator=(const WaveformView&) = delete;

    // Other channels or another speed clear the picture; anything else redraws
    // the wave already there.
    void applySettings(const WaveformSettings& settings);

    // The level at a lane's edge while auto gain moves it (the settings' Top level
    // otherwise): the wave already there is redrawn to it, unlike the
    // Spectrogram's colours, so that its heights compare.
    void setTopDb(double topDb);

    // The host plays a song, whose bars the columns to come have.
    void setSong(bool plays);

    // Line up with the Spectrogram's time axis, if there is one (Kathos Suite), or
    // no longer. Call every frame, before what follows.
    void lineUp();
    double pointsPerSecond() const;
    // Columns to append per second of audio.
    double columnsPerSecond() const;
    // How much of it the plot holds.
    double secondsShown() const;
    // How far behind the newest audio the newest column is to be, in seconds.
    double delay() const;
    // Width of the labels right of the plot.
    double plotInsetRight() const;

    // Add one column at the right. Call flush() once per frame afterwards.
    void append(const Column& column);
    // Put the columns appended since the last flush on screen, shifted by
    // `phase` columns (0..1): how far time has moved past the newest column.
    // Call every frame, also when no column was added, for even motion.
    void flush(double phase);
    // Put another top level or other settings on screen where no frame follows:
    // the wave stays where it is.
    void flush();

    // The system's view, for EditorShell.
    void* native() const;

private:
    struct Native;
    std::unique_ptr<Native> _native;
};

} // namespace kathos::waveform
