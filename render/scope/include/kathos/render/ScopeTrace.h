//
//  ScopeTrace.h
//  kathos-render
//
//  How large and how bright Kathos Vectorscope's trace image is. Plain C++.
//

#pragma once

#include <kathos/scope/ScopeLayout.h>
#include <kathos/scope/ScopeSettings.h>

#include <algorithm>
#include <cmath>

namespace kathos::scope {

constexpr int kTraceMinSide = 32;

// The image's side in pixels for a plot of `width` points at `scale` pixels
// per point: device pixels, in steps so a live resize does not reallocate (and
// clear) the afterglow on every mouse move.
inline int traceSide(double width, double scale) {
    constexpr int kStep = 16, kMaxSide = 1024;
    const int side = static_cast<int>(std::lround(width * scale / kStep)) * kStep;
    return std::clamp(side, kTraceMinSide, kMaxSide);
}

// The dot size is set in points; the image works in its own pixels.
inline float traceDotSize(const ScopeSettings& s, double width, int side) {
    return static_cast<float>(scope_layout::dotSize(s.dotSizeTenths / 10.0, width) * (side / width));
}

// What is left of the image after `dt` seconds.
inline float traceKeep(const ScopeSettings& s, double dt) {
    return static_cast<float>(std::exp(-std::max(dt, 0.0) / (s.persistenceMs / 1000.0)));
}

// Energy per sample, normalised so brightness does not depend on the sample
// rate or the afterglow time, and only mildly on panel size.
inline float traceEnergy(const ScopeSettings& s, int side, double sampleRate) {
    // 0-100 slider -> 0.1x .. 4x, exponential so each step looks even.
    const float brightness = 0.1f * std::pow(40.0f, static_cast<float>(s.brightness) / 100.0f);
    return static_cast<float>(brightness * 2.0 * side * std::sqrt(static_cast<double>(side)) /
                              (sampleRate * (s.persistenceMs / 1000.0)));
}

} // namespace kathos::scope
