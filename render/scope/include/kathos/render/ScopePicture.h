//
//  ScopePicture.h
//  kathos-render
//
//  Kathos Vectorscope's picture round the trace: the grid and its labels, and
//  the correlation meter. The trace itself is an image of its own, which the
//  view lays over the grid. Plain C++, the same on every system. y grows
//  upwards, as in scope_layout.
//

#pragma once

#include "kathos/render/Canvas.h"

#include <kathos/scope/ScopeLayout.h>
#include <kathos/scope/ScopeSettings.h>
#include <kathos/scope/StereoAnalysis.h>

#include <cstdint>
#include <map>
#include <string>

namespace kathos::scope {

// Where everything goes in a view of `size`.
scope_layout::Result layoutFor(ui::Size size, const ScopeSettings& settings);

struct ScopePicture {
    const ScopeSettings& settings;
    const ScopeColors& colours;   // the settings' light or dark ones
    const scope_layout::Result& layout;
};

// The background, the grid with its labels and the still part of the
// correlation meter: its tracks, names and scale.
void drawStill(ui::Canvas& canvas, ui::Size size, const ScopePicture& picture);

// The moving part of the correlation meter: the bars and their readouts, one
// row for all of the sound, or for its low, mid and high.
class CorrelationBars {
public:
    static constexpr int kRows = scope_layout::kMaxBars;

    void configure(const ScopeSettings& settings);
    // The reading a row moves to, -1..1.
    void setTarget(int row, float value, bool silent);
    // `dt` seconds pass. Returns whether the picture changed.
    bool advance(double dt);
    void reset();

    // `negative`: the colour of readings below zero (0xAARRGGBB).
    void draw(ui::Canvas& canvas, const ScopePicture& picture, uint32_t negative);

private:
    struct Row {
        float target = 0.0f, shown = 0.0f;
        bool targetSilent = true, shownSilent = true;
        stereo::HeldRange range;   // how far the reading has swung recently
    };
    ui::Size textSize(const std::string& text, const ui::Font& font);

    Row _rows[kRows];
    std::map<std::string, ui::Size> _sizes;   // of the readouts, which are measured every frame
    double _sizesFor = 0.0;                   // the font size they are of
};

} // namespace kathos::scope
