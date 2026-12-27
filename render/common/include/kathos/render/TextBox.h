//
//  TextBox.h
//  kathos-render
//
//  Text placed in a box, and numbers as text, for the pictures drawn through
//  Canvas.h. Plain C++.
//

#pragma once

#include "kathos/render/Canvas.h"

#include <algorithm>
#include <cstdio>
#include <string>
#include <vector>

namespace kathos::ui {

enum class Align { Left, Centre, Right };

// Where text of `size` starts in `box`, centred vertically.
inline Point placeInBox(const Size& size, const Rect& box, Align align) {
    double x = box.x;
    if (align == Align::Centre) x += (box.w - size.w) / 2.0;
    if (align == Align::Right) x += box.w - size.w;
    return {x, box.y + (box.h - size.h) / 2.0};
}

// Draw `text` in `box`, shrunk to fit its width, but not below 6 points.
inline void drawInBox(Canvas& canvas, const std::string& text, const Rect& box, Font font, Colour colour,
                      Align align = Align::Centre) {
    if (box.w <= 0 || text.empty()) return;
    Size size = Canvas::textSize(text, font);
    if (size.w > box.w) {
        font.size = std::max(6.0, font.size * box.w / size.w);
        size = Canvas::textSize(text, font);
    }
    canvas.drawText(text, placeInBox(size, box, align), font, colour);
}

// Draw the line in `box` if it fits its width; returns whether it was drawn.
inline bool drawIfFits(Canvas& canvas, const std::vector<TextRun>& runs, const Rect& box, Align align) {
    const Size size = Canvas::textSize(runs);
    if (size.w > box.w + 0.5 || box.w <= 0) return false;
    canvas.drawText(runs, placeInBox(size, box, align));
    return true;
}

// `value` with that many decimals and the real minus sign (U+2212).
inline std::string numberText(double value, int decimals) {
    char digits[64];
    std::snprintf(digits, sizeof digits, "%.*f", decimals, value);
    std::string text;
    for (const char* c = digits; *c; ++c) {
        if (*c == '-') text += "−";
        else if (*c == ',') text += '.';   // the host changed the C locale
        else text += *c;
    }
    return text;
}

} // namespace kathos::ui
