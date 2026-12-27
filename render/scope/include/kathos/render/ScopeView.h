//
//  ScopeView.h
//  kathos-render (ported from foo_jl_vectorscope_mac VectorscopeView.h)
//
//  Kathos Vectorscope's view: the grid and the correlation bars
//  (ScopePicture.h), and over the grid the afterglow trace. Plain C++, one
//  implementation per system, chosen by the build. Main thread only.
//

#pragma once

#include "kathos/render/Canvas.h"

#include <kathos/scope/ScopeSettings.h>

#include <cstddef>
#include <memory>

namespace kathos::scope {

class ScopeView {
public:
    explicit ScopeView(ui::Size size);
    ~ScopeView();
    ScopeView(const ScopeView&) = delete;
    ScopeView& operator=(const ScopeView&) = delete;

    // Apply display settings (colors, trace style, layout).
    void applySettings(const ScopeSettings& settings);

    // Advance the afterglow by `dt` seconds and add `count` goniometer points
    // (interleaved x/y, -1..1, y up; may be 0 with null pointers). `bands`
    // holds the same points split into low / mid / high and is drawn instead
    // of `xy` when the trace is coloured by band.
    void advanceTrace(const float* xy, const float* const* bands, size_t count, double sampleRate, double dt);

    // Latest correlation readings (-1..+1). `bands` holds low / mid / high and
    // is only shown in the three-band layout. The bars ease towards the new
    // values on the next advanceTrace().
    void setCorrelation(float wide, bool wideSilent, const float* bands, const bool* bandsSilent);

    // The system's view, for EditorShell.
    void* native() const;

private:
    struct Native;
    std::unique_ptr<Native> _native;
};

} // namespace kathos::scope
