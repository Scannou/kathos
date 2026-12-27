//
//  SpectrumTrace.h
//  kathos-render
//
//  What the graphics card is given to draw of Kathos Analyzer's moving
//  picture: the curves, their fills and the bars, from back to front.
//  SpectrumGpu is the Mac's, with Metal; a system without one has the canvas
//  draw them (SpectrumLevels). Plain C++.
//

#pragma once

#include "kathos/render/Canvas.h"

#include <vector>

namespace kathos::ui {

class SpectrumTrace {
public:
    // A curve height where there is no line (see addLine).
    static constexpr float kNoLine = -1e9f;

    virtual ~SpectrumTrace() = default;

    // Curves are given as samples along the frequency axis, a little finer
    // than the pixels: sampleCount() of them, the i-th at sampleFraction(i)
    // of the plot (just outside 0..1 at the ends when the plot does not
    // start on a whole pixel).
    virtual int sampleCount() const = 0;
    virtual double sampleFraction(int i) const = 0;
    // Levels 0..1 (or kNoLine); returns the curve's index for the calls below.
    virtual int addCurve(const std::vector<float>& levels) = 0;

    // The area under a curve, from `bottom` at the floor to `top` at level
    // `topLevel`.
    virtual void addArea(int curve, const Colour& bottom, const Colour& top, float topLevel) = 0;
    // A stripe per sample along the whole magnitude axis, `strengths` (0..1,
    // one per sample) its opacity; only under curve `under` unless it is -1.
    virtual void addStripes(const std::vector<float>& strengths, int under, const Colour& colour) = 0;
    // The curve itself, `width` points thick, with round joins.
    virtual void addLine(int curve, double width, const Colour& colour) = 0;

    // Rectangles from here on show through stripes across the magnitude
    // axis: `lit` of every `pitch` points. 0 turns that off.
    virtual void setLedStripes(double pitch, double lit) = 0;
    // Rectangles in points; the colour runs along the magnitude axis.
    virtual void addRects(const std::vector<Rect>& rects, const Colour& bottom, const Colour& top) = 0;
};

} // namespace kathos::ui
