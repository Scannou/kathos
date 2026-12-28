//
//  ColourMix.h
//  kathos-render
//
//  Colours made from others, for the pictures drawn through Canvas.h. All in
//  Display P3, as the theme colours are, so that saturated ones stay so.
//  Plain C++.
//

#pragma once

#include "kathos/render/Canvas.h"

#include <algorithm>
#include <cmath>

namespace kathos::ui {

// From `a` (t = 0) to `b` (t = 1), alpha too.
inline Colour mix(const Colour& a, double t, const Colour& b) {
    Colour c;
    c.r = a.r + (b.r - a.r) * t;
    c.g = a.g + (b.g - a.g) * t;
    c.b = a.b + (b.b - a.b) * t;
    c.a = a.a + (b.a - a.a) * t;
    return c;
}

// The same colour in sRGB terms, for systems that draw in it. What does not fit
// is cut off channel by channel.
inline Colour srgbFromP3(const Colour& c) {
    const auto linear = [](double v) { return v <= 0.04045 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4); };
    const auto encoded = [](double v) {
        v = std::clamp(v, 0.0, 1.0);
        return v <= 0.0031308 ? v * 12.92 : 1.055 * std::pow(v, 1.0 / 2.4) - 0.055;
    };
    const double r = linear(c.r), g = linear(c.g), b = linear(c.b);
    Colour out;
    out.r = encoded(1.2249401763 * r - 0.2249401763 * g);
    out.g = encoded(-0.0420569547 * r + 1.0420569547 * g);
    out.b = encoded(-0.0196375546 * r - 0.0786360454 * g + 1.0982736000 * b);
    out.a = c.a;
    return out;
}

// And back: a colour given in sRGB. All of them fit.
inline Colour p3FromSrgb(const Colour& c) {
    const auto linear = [](double v) { return v <= 0.04045 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4); };
    const auto encoded = [](double v) {
        v = std::clamp(v, 0.0, 1.0);
        return v <= 0.0031308 ? v * 12.92 : 1.055 * std::pow(v, 1.0 / 2.4) - 0.055;
    };
    const double r = linear(c.r), g = linear(c.g), b = linear(c.b);
    Colour out;
    out.r = encoded(0.8224621210 * r + 0.1775378790 * g);
    out.g = encoded(0.0331941989 * r + 0.9668058011 * g);
    out.b = encoded(0.0170826307 * r + 0.0723974407 * g + 0.9105199286 * b);
    out.a = c.a;
    return out;
}

inline const Colour kWhite{0xFFFFFFFFu}, kBlack{0xFF000000u};

inline double luminance(const Colour& c) { return 0.2126 * c.r + 0.7152 * c.g + 0.0722 * c.b; }
// White on a dark background, black on a light one.
inline Colour inkOn(const Colour& background) { return luminance(background) < 0.5 ? kWhite : kBlack; }

// Hue, saturation and brightness, each 0..1.
struct Hsb {
    double h = 0.0, s = 0.0, b = 0.0;
};

inline Hsb hsbOf(const Colour& c) {
    const double most = std::max({c.r, c.g, c.b}), range = most - std::min({c.r, c.g, c.b});
    Hsb out{0.0, most > 0.0 ? range / most : 0.0, most};
    if (range <= 0.0) return out;
    out.h = most == c.r ? (c.g - c.b) / range : most == c.g ? 2.0 + (c.b - c.r) / range : 4.0 + (c.r - c.g) / range;
    out.h /= 6.0;
    if (out.h < 0.0) out.h += 1.0;
    return out;
}

inline Colour colourOf(const Hsb& c) {
    const double at = (c.h - std::floor(c.h)) * 6.0;
    // How much of a primary is left `distance` sixths from it round the wheel.
    const auto channel = [&](double primary) {
        const double distance = std::min(std::fabs(at - primary), 6.0 - std::fabs(at - primary));
        return c.b * (1.0 - c.s * std::clamp(distance - 1.0, 0.0, 1.0));
    };
    Colour out;
    out.r = channel(0.0);
    out.g = channel(2.0);
    out.b = channel(4.0);
    return out;
}

} // namespace kathos::ui
