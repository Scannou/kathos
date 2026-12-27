//
//  CanvasTarget.h
//  kathos-render
//
//  What a Canvas draws into on Windows: a Direct2D device context with a
//  bitmap set as its target, and what the canvas keeps between two calls. A
//  view keeps one per device and calls begin() and end() round each drawing
//  pass; Canvas(&target) draws in between.
//

#pragma once

#include "kathos/render/Canvas.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <d2d1_1.h>
#include <wrl/client.h>

#include <vector>

namespace kathos::ui {

template <class T>
using ComPtr = Microsoft::WRL::ComPtr<T>;

// Shared by everything drawn on this thread; made on first use.
ID2D1Factory1* d2dFactory();

class CanvasTarget {
public:
    explicit CanvasTarget(ComPtr<ID2D1DeviceContext> context) : _context(std::move(context)) {}
    CanvasTarget(const CanvasTarget&) = delete;
    CanvasTarget& operator=(const CanvasTarget&) = delete;

    // A pass into the context's target, `height` points tall at `scale` pixels
    // per point. `up`: the picture's y grows upwards.
    void begin(double height, double scale, bool up);
    // Returns what EndDraw does: D2DERR_RECREATE_TARGET when the device is gone
    // and everything made from it has to be made again.
    HRESULT end();
    // From here on y grows that way, in the pass begun.
    void setUp(bool up) { _up = up; }

private:
    friend class Canvas;

    // What to undo when a Scope ends, newest last.
    enum class Pushed { Scope, Clip, Layer };

    D2D1_POINT_2F at(Point p) const;
    D2D1_RECT_F at(const Rect& r) const;
    ID2D1SolidColorBrush* brush(const Colour& colour);

    // The path being built, started on first use.
    ID2D1GeometrySink* path();
    void endFigure(D2D1_FIGURE_END end);
    // The finished path; a new one starts afterwards. Null when nothing was
    // added.
    ComPtr<ID2D1PathGeometry> takePath();

    void pushLayer(ID2D1Geometry* mask);
    // Undo down to and including the last Scope, or all of it.
    void pop(bool all);

    // Run draw(context) and, under it, the shadow it throws while one is set.
    template <class Draw>
    void paint(Draw&& draw);
    // Fill the band between two points with a gradient along it.
    void fillBand(Point from, Point to, ID2D1Brush* brush);
    ComPtr<ID2D1GradientStopCollection> stops(const std::vector<GradientStop>& stops);

    ComPtr<ID2D1DeviceContext> _context;
    ComPtr<ID2D1DeviceContext> _shadowContext;   // records what throws a shadow
    ComPtr<ID2D1SolidColorBrush> _brush;
    ComPtr<ID2D1PathGeometry> _path;
    ComPtr<ID2D1GeometrySink> _sink;
    bool _inFigure = false;
    double _height = 0.0;
    bool _up = false;
    std::vector<Pushed> _pushed;
    std::vector<Shadow> _shadows;   // the one in force is the last; none: alpha 0
};

} // namespace kathos::ui
