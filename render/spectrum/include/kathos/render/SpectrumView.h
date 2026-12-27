//
//  SpectrumView.h
//  kathos-render (ported from foo_jl_spectrum_mac SpectrumView.h)
//
//  Kathos Analyzer's view: the spectrum (SpectrumPicture.h) as bars or a
//  curve, with the shadow layer, peak caps or line, dB guides and frequency
//  labels. Hover to read the frequency, note and level under the cursor.
//  Plain C++, one implementation per system, chosen by the build. Main thread
//  only.
//

#pragma once

#include "kathos/render/Canvas.h"

#include <kathos/spectrum/SpectrumSettings.h>

#include <cstddef>
#include <functional>
#include <memory>

namespace kathos::spectrum {

class SpectrumView {
public:
    explicit SpectrumView(ui::Size size);
    ~SpectrumView();
    SpectrumView(const SpectrumView&) = delete;
    SpectrumView& operator=(const SpectrumView&) = delete;

    // Apply display settings (colors, style, layout, axis range).
    void applySettings(const SpectrumSettings& settings);
    // Level at the top of the plot while auto gain moves it (the settings' Top
    // otherwise).
    void setTopDb(double topDb);
    // Sample rate of the audio shown. The analyzer stops at half of it, and so
    // do the frequency grid, labels and readout.
    void setSampleRate(double rate);
    // Latest bar levels, shadow fill, peak positions and, in Mid + side mode,
    // the side channel (null otherwise); each 0..1 with `count` entries.
    void setBars(const float* bars, const float* shadow, const float* peaks, const float* side, size_t count);

    // Width right of the plot: the dB scale (horizontal) or the frequency
    // labels (vertical), when shown.
    double plotInsetRight() const;
    // Bar count that follows the view size: in Curve mode one curve point per
    // kCurvePointPitch points along the frequency axis, otherwise ("Auto"
    // bars) one bar per kAutoBarPitch points.
    int autoBarCount() const;
    // LED segments still glow after the level left them: the view needs frames
    // (new bars or not) until this turns false.
    bool glowing() const;

    // What a plain click on the view does (the peak line starts again from
    // there).
    void setOnClick(std::function<void()> run);

    // The system's view, for EditorShell.
    void* native() const;

private:
    struct Native;
    std::unique_ptr<Native> _native;
};

} // namespace kathos::spectrum
