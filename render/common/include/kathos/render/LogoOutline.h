//
//  LogoOutline.h
//  kathos-render
//
//  The Kathos logo (assets/brand/kathos-logo/outline) as a vector path, drawn in
//  a single colour as the brand README asks: the theme decides the colour.
//  Plain C++.
//

#pragma once

#include "kathos/render/Canvas.h"

#include <vector>

namespace kathos::ui {

enum class LogoKind {
    Lockup,   // small mark + "KATHOS", for 24 pt tall headers
    Mark,     // ring + figure, for 48 pt and up
};

struct LogoOutline {
    struct Segment {
        enum class Kind { Move, Line, Curve, Close };
        Kind kind = Kind::Close;
        Point p;                    // where it goes
        Point control1, control2;   // of a curve
    };
    Size size;   // the drawing's, y down
    std::vector<Segment> segments;
};

// Parsed once.
const LogoOutline& logoOutline(LogoKind kind);

// The width that keeps the logo's aspect ratio at `height`, in whole points.
double logoWidth(LogoKind kind, double height);

// Fill the logo into `box`: as large as fits, on the left, centred vertically.
// For pictures whose y grows downwards.
void drawLogo(Canvas& canvas, LogoKind kind, const Rect& box, Colour colour);

} // namespace kathos::ui
