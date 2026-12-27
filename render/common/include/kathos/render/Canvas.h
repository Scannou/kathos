//
//  Canvas.h
//  kathos-render
//
//  What an analyzer's picture is drawn with: a thin layer over the system's
//  own drawing, so that the pictures are plain C++ and the same on every
//  system. One class with an implementation per system, picked by the build
//  (mac/Canvas.mm: Core Graphics and AppKit's text), so a call costs no more
//  than the system's own.
//
//  Coordinates are points with y growing downwards. A Canvas lives for one
//  drawing pass, on the thread that draws.
//

#pragma once

#include <cstdint>
#include <string>

namespace kathos::ui {

struct Point {
    double x = 0.0, y = 0.0;
};

struct Size {
    double w = 0.0, h = 0.0;
};

struct Rect {
    double x = 0.0, y = 0.0, w = 0.0, h = 0.0;
};

// A theme colour (0xAARRGGBB in Display P3, see ThemeColor.h), its alpha
// scaled by `alpha`. That is kept apart, as eight bits would round it.
struct Colour {
    uint32_t argb = 0xFF000000u;
    double alpha = 1.0;
};

enum class Cap { Butt, Round };
enum class Join { Miter, Round };

struct Stroke {
    Colour colour;
    double width = 1.0;
    Cap cap = Cap::Butt;
    Join join = Join::Miter;
};

enum class Weight { Regular, Semibold };

// The system's user interface font.
struct Font {
    double size = 11.0;
    Weight weight = Weight::Regular;
    bool tabularDigits = false;   // digits of one width, so that numbers do not jitter
};

class Canvas {
public:
    // Draws into `context`, which outlives the canvas. On the Mac a
    // CGContextRef that is also the current NSGraphicsContext's, flipped.
    explicit Canvas(void* context) : _context(context) {}
    Canvas(const Canvas&) = delete;
    Canvas& operator=(const Canvas&) = delete;

    // Replace what is there with the colour, its alpha too.
    void clear(const Rect& rect, Colour colour);

    // Build the current path; the calls below draw it and start a new one.
    void moveTo(Point p);
    void lineTo(Point p);
    void closePath();
    void stroke(const Stroke& stroke);
    void fillAndStroke(Colour fill, const Stroke& stroke);

    void strokeCircle(Point centre, double radius, const Stroke& stroke);

    // One line of UTF-8 text, from its top left corner.
    static Size textSize(const std::string& text, const Font& font);
    void drawText(const std::string& text, Point topLeft, const Font& font, Colour colour);

private:
    void* _context;
};

} // namespace kathos::ui
