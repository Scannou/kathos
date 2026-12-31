//
//  Canvas.h
//  kathos-render
//
//  What an analyzer's picture is drawn with: a thin layer over the system's
//  own drawing, so that the pictures are plain C++ and the same on every
//  system. One class with an implementation per system, picked by the build
//  (mac/Canvas.mm: Core Graphics and AppKit's text; win/Canvas.cpp: Direct2D
//  and DirectWrite), so a call costs no more than the system's own.
//
//  Coordinates are points with y growing downwards, or upwards for a picture
//  that says so: its view then hands over a context that way up. Text stands
//  upright in both. A Canvas lives for one drawing pass, on the thread that
//  draws.
//

#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace kathos::ui {

struct Point {
    double x = 0.0, y = 0.0;
};

struct Size {
    double w = 0.0, h = 0.0;
};

struct Rect {
    double x = 0.0, y = 0.0, w = 0.0, h = 0.0;

    bool empty() const { return w <= 0.0 || h <= 0.0; }
    double maxX() const { return x + w; }
    double maxY() const { return y + h; }
    double midX() const { return x + w / 2; }
    double midY() const { return y + h / 2; }
    bool contains(Point p) const { return p.x >= x && p.x < maxX() && p.y >= y && p.y < maxY(); }
    bool intersects(const Rect& r) const { return x < r.maxX() && r.x < maxX() && y < r.maxY() && r.y < maxY(); }
    // Smaller by this much on each side; larger when negative.
    Rect inset(double dx, double dy) const { return {x + dx, y + dy, w - 2 * dx, h - 2 * dy}; }
    Rect offset(double dx, double dy) const { return {x + dx, y + dy, w, h}; }

    bool operator==(const Rect&) const = default;
};

// A colour in Display P3, 0..1, its alpha not multiplied in.
struct Colour {
    double r = 0.0, g = 0.0, b = 0.0, a = 1.0;

    Colour() = default;
    // A theme colour, 0xAARRGGBB (see ThemeColor.h), its alpha scaled by `alpha`.
    Colour(uint32_t argb, double alpha = 1.0)
        : r(((argb >> 16) & 0xFF) / 255.0), g(((argb >> 8) & 0xFF) / 255.0), b((argb & 0xFF) / 255.0),
          a((argb >> 24) / 255.0 * alpha) {}

    bool operator==(const Colour&) const = default;
};

// The colour with `alpha` in place of its own.
inline Colour withAlpha(Colour colour, double alpha) {
    colour.a = alpha;
    return colour;
}

enum class Cap { Butt, Round };
enum class Join { Miter, Round };

struct Stroke {
    Colour colour;
    double width = 1.0;
    Cap cap = Cap::Butt;
    Join join = Join::Miter;
    double dash = 0.0, gap = 0.0;   // points drawn and left out in turn; no dash: a solid line
};

// Thrown by everything drawn while it is set: `right` and `up` points away,
// its edge softened over `blur` points.
struct Shadow {
    double right = 0.0, up = 0.0;
    double blur = 0.0;
    Colour colour;
};

enum class Weight { Regular, Medium, Semibold, Bold };

// The system's user interface font.
struct Font {
    double size = 11.0;
    Weight weight = Weight::Regular;
    bool tabularDigits = false;   // digits of one width, so that numbers do not jitter
    double tracking = 0.0;        // points between letters, on top of the font's own
    bool monospaced = false;      // the system's font for code, every letter of one width

    bool operator==(const Font&) const = default;
};

// A colour at a place (0..1) along a gradient.
struct GradientStop {
    double at = 0.0;
    Colour colour;
};

// How far a font reaches above and below its baseline, both positive.
struct FontHeight {
    double ascent = 0.0, descent = 0.0;
};

// A piece of a line of text.
struct TextRun {
    std::string text;   // UTF-8
    Font font;
    Colour colour;
    double raise = 0.0;   // points above the line's baseline

    bool operator==(const TextRun&) const = default;
};

class Canvas {
public:
    // Draws into `context`, which outlives the canvas. On Windows a
    // CanvasTarget (win/CanvasTarget.h), between its begin() and end(). On the
    // Mac a CGContextRef that is also the current NSGraphicsContext's, which must be
    // flipped just when y grows downwards.
    explicit Canvas(void* context) : _context(context) {}
    Canvas(const Canvas&) = delete;
    Canvas& operator=(const Canvas&) = delete;

    // While it lives the clip and the shadow can be changed; then they are as
    // before.
    class Scope {
    public:
        explicit Scope(Canvas& canvas) : _canvas(canvas) { _canvas.save(); }
        ~Scope() { _canvas.restore(); }
        Scope(const Scope&) = delete;
        Scope& operator=(const Scope&) = delete;

    private:
        Canvas& _canvas;
    };
    void setShadow(const Shadow& shadow);

    // Replace what is there with the colour, its alpha too.
    void clear(const Rect& rect, Colour colour);
    void fillRect(const Rect& rect, Colour colour) { fillRects(&rect, 1, colour); }
    // Rectangles that do not overlap; empty ones draw nothing.
    void fillRects(const Rect* rects, size_t count, Colour colour);
    void fillEllipse(const Rect& bounds, Colour colour);

    // Build the current path; the calls below draw it and start a new one.
    void moveTo(Point p);
    void lineTo(Point p);
    void curveTo(Point control1, Point control2, Point p);
    void closePath();
    void addRoundedRect(const Rect& rect, double radius);
    // Clockwise, angles in radians from the right.
    void addArc(Point centre, double radius, double from, double to);
    void fill(Colour colour);
    void stroke(const Stroke& stroke);
    void fillAndStroke(Colour fill, const Stroke& stroke);

    // Draw only inside the current path, a rectangle, or rectangles that do not
    // overlap, from here on (see Scope).
    void clip();
    void clip(const Rect& rect) { clip(&rect, 1); }
    void clip(const Rect* rects, size_t count);

    void strokeCircle(Point centre, double radius, const Stroke& stroke);

    // From one colour to the other, over the whole clip: across the band
    // between two points, nothing outside it; or from a centre outwards, the
    // outer colour going on past the radius.
    void linearGradient(Point from, Point to, Colour first, Colour second);
    void linearGradient(Point from, Point to, const std::vector<GradientStop>& stops);
    void radialGradient(Point centre, double radius, Colour inner, Colour outer);

    static FontHeight fontHeight(const Font& font);
    // One line of UTF-8 text, from its top left corner (y upwards: from its
    // bottom left one).
    static Size textSize(const std::string& text, const Font& font);
    void drawText(const std::string& text, Point corner, const Font& font, Colour colour);
    // Several pieces on one baseline.
    static Size textSize(const std::vector<TextRun>& runs);
    void drawText(const std::vector<TextRun>& runs, Point corner);

private:
    void save();
    void restore();

    void* _context;
};

} // namespace kathos::ui
