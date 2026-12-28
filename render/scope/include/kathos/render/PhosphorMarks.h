//
//  PhosphorMarks.h
//  kathos-render
//
//  What Kathos Vectorscope's afterglow is given to draw on the graphics card,
//  frame by frame: the marks the beam leaves, as PhosphorBuffer lays them down,
//  and whether anything is still lit. The systems' own code (PhosphorGpu)
//  fades the image, adds the marks and shows it. Plain C++.
//

#pragma once

#include <kathos/scope/PhosphorBuffer.h>

#include <cstddef>
#include <cstdint>
#include <vector>

namespace kathos::ui {

class PhosphorMarks {
public:
    // One mark of the trace, as the shaders read it.
    struct Mark {
        float ax, ay, bx, by;   // image pixels, row 0 at the top
        float energy;
        uint32_t kind;          // kSegment, kPoint or kDisc
    };
    static constexpr uint32_t kSegment = 0;   // the beam from a to b
    static constexpr uint32_t kPoint = 1;     // a single point, spread bilinearly
    static constexpr uint32_t kDisc = 2;      // a dot of the set size

    // Below this a pixel is dropped, as in PhosphorBuffer.
    static constexpr float kFloor = 1e-3f;
    // Brightest a pixel is kept. Far past saturation (the tone curve shows
    // anything over ~250 at full), and inside half floats, whose largest value
    // is 65504: an overflow would stay infinite for good.
    static constexpr float kCap = 30000.0f;

    // As PhosphorBuffer::setDotSize, in the image's pixels.
    void setDotSize(float pixels);
    float discRadius() const { return _discRadius; }   // 0: dots are single points
    float discScale() const { return _discScale; }

    // Nothing is lit, and the trace breaks.
    void clear();
    bool lit() const { return _lit; }

    // The marks of `count` points of each of `layers` traces (interleaved x/y,
    // -1..1, y up) at `energy` each in an image of `side` pixels, connected or
    // as dots. With no points the trace breaks and the image only fades; after
    // `dt` seconds more of that at an afterglow of `persistence` seconds
    // nothing is left of it. Returns whether there is a frame to draw.
    bool lay(const float* const* points, int layers, size_t count, float energy, bool connect, int side, double dt,
             double persistence);
    const std::vector<Mark>& marks(int layer) const { return _marks[layer]; }

private:
    std::vector<Mark> _marks[kPhosphorBands];
    float _discRadius = 0.0f;
    float _discScale = 1.0f;
    bool _lit = false;          // something was drawn and has not faded yet
    double _quietFor = 0.0;     // seconds without new points
    bool _havePrev[kPhosphorBands] = {false, false, false};
    float _prevX[kPhosphorBands] = {0, 0, 0}, _prevY[kPhosphorBands] = {0, 0, 0};
};
static_assert(sizeof(PhosphorMarks::Mark) == 24, "matches the shaders' Mark");

} // namespace kathos::ui
