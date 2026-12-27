//
//  SpectrumGpu.h
//  kathos-render
//
//  SpectrumTrace with Metal, into a layer of its own between the grid and the
//  labels over the plot. The CPU sends the curve heights and the bar
//  rectangles; edges are antialiased in the shaders, by how much of a pixel
//  a shape covers, so the picture matches what Core Graphics draws.
//
//  A frame is begin(), the shapes from back to front, end().
//

#pragma once

#import <Cocoa/Cocoa.h>
#import <QuartzCore/QuartzCore.h>

#include "kathos/render/SpectrumTrace.h"

#include <memory>
#include <vector>

namespace kathos::ui {

class SpectrumGpu final : public SpectrumTrace {
public:
    // Null without a Metal device or when the shaders do not build.
    static std::unique_ptr<SpectrumGpu> create();
    ~SpectrumGpu() override;

    CALayer* layer() const;
    // The layer's colour space, which every colour is converted to.
    void setColorSpace(NSColorSpace* space);

    // Start a frame for a view of `size` points at `scale` pixels per point,
    // its plot at `plot` (points, y up). Frequency runs up when `vertical`,
    // else to the right.
    void begin(Size size, double scale, const Rect& plot, bool vertical);
    void end();

    int sampleCount() const override { return _columns * _perPixel + 1; }
    double sampleFraction(int i) const override;
    int addCurve(const std::vector<float>& levels) override;
    void addArea(int curve, const Colour& bottom, const Colour& top, float topLevel) override;
    void addStripes(const std::vector<float>& strengths, int under, const Colour& colour) override;
    void addLine(int curve, double width, const Colour& colour) override;
    void setLedStripes(double pitch, double lit) override;
    void addRects(const std::vector<Rect>& rects, const Colour& bottom, const Colour& top) override;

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
