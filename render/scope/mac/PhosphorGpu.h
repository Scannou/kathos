//
//  PhosphorGpu.h
//  kathos-render
//
//  Kathos Vectorscope's afterglow on the GPU: what PhosphorBuffer does on the CPU,
//  drawn with Metal into a layer of its own. The image lives in a float
//  texture, one channel per band. Every frame the GPU fades it, adds the
//  new trace (segments and dots, blended additively) and tone-maps it into
//  the layer with the colours PhosphorBuffer would use. The CPU only sends
//  the trace's points, so nothing the size of the image crosses the bus
//  and the main thread stays free.
//

#pragma once

#import <QuartzCore/QuartzCore.h>

#include "kathos/render/PhosphorMarks.h"

#include <kathos/scope/PhosphorBuffer.h>

#include <cstddef>
#include <cstdint>
#include <memory>

namespace kathos::ui {

class PhosphorGpu {
public:
    // Null without a Metal device or when the shaders do not build.
    static std::unique_ptr<PhosphorGpu> create();
    ~PhosphorGpu();

    // The layer the trace is shown in, sized by the caller.
    CALayer* layer() const;

    // A side x side image, cleared. No-op when the size is unchanged.
    void resize(int side);
    int side() const { return _side; }
    // Drop the image and break the trace.
    void clear();
    // As PhosphorBuffer::setDotSize, in the image's pixels.
    void setDotSize(float pixels) { _marks.setDotSize(pixels); }
    // The colour space of the colours below, and of the layer.
    void setColorSpace(CGColorSpaceRef space);
    // One colour: the table from buildPhosphorLUT(). Bands: their colours
    // (0xAARRGGBB), mixed as renderPhosphorBands() mixes them.
    void setColours(const uint32_t lut[256], const uint32_t bandARGB[kPhosphorBands], bool bands, bool hotCore);

    // One frame: fade the image by `keep`, add `count` points of each of
    // `layers` traces (interleaved x/y, -1..1, y up; band 0, 1, 2 in that
    // order) at `energy` each, connected or as dots, and show it. With no
    // points the trace breaks and the image only fades. `persistence` is
    // the afterglow time in seconds. Returns false once nothing is left to
    // show.
    bool frame(const float* const* points, int layers, size_t count, float energy, float keep, bool connect,
               double dt, double persistence);

private:
    PhosphorGpu() = default;
    struct Objects;
    std::unique_ptr<Objects> _o;

    int _side = 0;
    bool _needsClear = true;
    PhosphorMarks _marks;
};

} // namespace kathos::ui
