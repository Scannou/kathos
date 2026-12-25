//
//  SpectrumGpu.h
//  kathos-render
//
//  Kathos Analyzer's moving picture on the GPU: the curves, their fills and
//  the bars, drawn with Metal into a layer of its own between the grid and
//  the labels over the plot. The CPU sends the curve heights and the bar
//  rectangles; edges are antialiased in the shaders, by how much of a pixel
//  a shape covers, so the picture matches what Core Graphics draws.
//
//  A frame is begin(), the shapes from back to front, end().
//

#pragma once

#import <Cocoa/Cocoa.h>
#import <QuartzCore/QuartzCore.h>

#include <memory>
#include <vector>

namespace kathos::ui {

class SpectrumGpu {
public:
    // Red, green, blue, alpha, not premultiplied, in the layer's colour space.
    struct Colour { float r = 0, g = 0, b = 0, a = 0; };
    // A curve height where there is no line (see addLine).
    static constexpr float kNoLine = -1e9f;

    // Null without a Metal device or when the shaders do not build.
    static std::unique_ptr<SpectrumGpu> create();
    ~SpectrumGpu();

    CALayer* layer() const;
    // The colour space of every Colour, and of the layer.
    void setColorSpace(CGColorSpaceRef space);

    // Start a frame for a view of `size` points at `scale` pixels per point,
    // its plot at `plot` (points, y up). Frequency runs up when `vertical`,
    // else to the right.
    void begin(CGSize size, CGFloat scale, CGRect plot, bool vertical);

    // Curves are given as samples along the frequency axis, a little finer
    // than the pixels: sampleCount() of them, the i-th at sampleFraction(i)
    // of the plot (just outside 0..1 at the ends when the plot does not
    // start on a whole pixel).
    int sampleCount() const { return _columns * _perPixel + 1; }
    double sampleFraction(int i) const;
    // Levels 0..1 (or kNoLine); returns the curve's index for the calls below.
    int addCurve(const std::vector<float>& levels);

    // The area under a curve, from `bottom` at the floor to `top` at level
    // `topLevel`.
    void addArea(int curve, Colour bottom, Colour top, float topLevel);
    // A stripe per sample along the whole magnitude axis, `strengths` (0..1,
    // one per sample) its opacity; only under curve `under` unless it is -1.
    void addStripes(const std::vector<float>& strengths, int under, Colour colour);
    // The curve itself, `width` points thick, with round joins.
    void addLine(int curve, CGFloat width, Colour colour);

    // Rectangles from here on show through stripes across the magnitude
    // axis: `lit` of every `pitch` points. 0 turns that off.
    void setLedStripes(CGFloat pitch, CGFloat lit);
    // A rectangle in points; the colour runs along the magnitude axis.
    void addRect(CGRect rect, Colour bottom, Colour top);

    void end();

private:
    SpectrumGpu() = default;
    struct Objects;
    std::unique_ptr<Objects> _o;
    double _scale = 1.0;
    double _from = 0.0, _to = 0.0;   // the plot along the frequency axis, pixels
    int _columns = 0;                // pixels along the frequency axis
    int _perPixel = 1;               // curve samples per pixel
};

} // namespace kathos::ui
