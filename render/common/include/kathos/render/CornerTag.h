//
//  CornerTag.h
//  kathos-render
//
//  A small tag ("AUTO", "FINE") in the top-right corner of a plot, in the
//  text colour on a backing of the panel colour, so that it stays readable
//  over the picture. While the editor's hover toolbar would cover it, it sits
//  just left of the toolbar, centred on its row. Plain C++.
//

#pragma once

#include "kathos/render/Canvas.h"

#include <algorithm>
#include <cmath>
#include <string>

namespace kathos::ui {

// Which way the picture's y grows.
enum class YAxis { Down, Up };

// `toolbar` is empty while it is hidden. Returns where the tag was drawn, for
// clicks, or an empty rectangle when the plot is too small for it.
inline Rect drawCornerTag(Canvas& canvas, const std::string& label, const Rect& plot, Colour text, Colour panel,
                          const Rect& toolbar, YAxis y = YAxis::Down) {
    const bool up = y == YAxis::Up;
    constexpr double kPadX = 4.0, kPadY = 1.0, kInset = 6.0, kGap = 6.0;
    Font font{9.0, Weight::Semibold};
    font.tracking = 0.6;
    const Size size = Canvas::textSize(label, font);
    const double w = std::ceil(size.w + 2.0 * kPadX), h = std::ceil(size.h + 2.0 * kPadY);
    const double top = up ? std::round(plot.maxY() - kInset - h) : std::round(plot.y + kInset);
    Rect box{std::round(plot.maxX() - kInset - w), top, w, h};
    if (!toolbar.empty() && box.inset(-kGap, -kGap).intersects(toolbar)) {
        box.x = std::round(toolbar.x - kGap - w);
        const double centred = std::round(toolbar.midY() - h / 2.0);
        box.y = up ? std::min(centred, top) : std::max(centred, top);
    }
    if (box.x < plot.x + kInset || (up ? box.y < plot.y + kInset : box.maxY() > plot.maxY() - kInset)) return {};
    canvas.addRoundedRect(box, 3.0);
    canvas.fill(withAlpha(panel, 0.75));
    canvas.addRoundedRect(box.inset(0.5, 0.5), 2.5);
    canvas.stroke({withAlpha(text, 0.5)});
    canvas.drawText(label, {box.x + kPadX, box.y + kPadY}, font, text);
    return box;
}

} // namespace kathos::ui
