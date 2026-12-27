//
//  CornerTag.h
//  kathos-render
//
//  A small tag ("FINE", "LINEAR") in the top-right corner of a plot, in the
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

// `toolbar` is empty while it is hidden. Returns where the tag was drawn, for
// clicks, or an empty rectangle when the plot is too small for it.
inline Rect drawCornerTag(Canvas& canvas, const std::string& label, const Rect& plot, Colour text, uint32_t panel,
                          const Rect& toolbar) {
    constexpr double kPadX = 4.0, kPadY = 1.0, kInset = 6.0, kGap = 6.0;
    Font font{9.0, Weight::Semibold};
    font.tracking = 0.6;
    const Size size = Canvas::textSize(label, font);
    const double w = std::ceil(size.w + 2.0 * kPadX), h = std::ceil(size.h + 2.0 * kPadY);
    const double top = std::round(plot.y + kInset);
    Rect box{std::round(plot.maxX() - kInset - w), top, w, h};
    if (!toolbar.empty() && box.inset(-kGap, -kGap).intersects(toolbar)) {
        box.x = std::round(toolbar.x - kGap - w);
        box.y = std::max(std::round(toolbar.midY() - h / 2.0), top);
    }
    if (box.x < plot.x + kInset || box.maxY() > plot.maxY() - kInset) return {};
    constexpr uint32_t kOpaque = 0xFF000000u;
    canvas.addRoundedRect(box, 3.0);
    canvas.fill({panel | kOpaque, 0.75});
    canvas.addRoundedRect(box.inset(0.5, 0.5), 2.5);
    canvas.stroke({{text.argb | kOpaque, 0.5}});
    canvas.drawText(label, {box.x + kPadX, box.y + kPadY}, font, text);
    return box;
}

} // namespace kathos::ui
