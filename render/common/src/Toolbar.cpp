//
//  Toolbar.cpp
//  kathos-render
//

#include "kathos/render/Toolbar.h"

#include "kathos/render/ColourMix.h"

#include <cmath>

namespace kathos::ui {

namespace {

constexpr double kButton = 30.0, kGap = 6.0;

Stroke pen(Colour colour) {
    Stroke s{colour, 1.3};
    s.cap = Cap::Round;
    s.join = Join::Round;
    return s;
}

void snowflake(Canvas& canvas, Point c, Colour colour) {
    constexpr double kArm = 7.5, kBranchAt = 4.4, kBranch = 2.7, kSixth = 1.0471975511965976;
    for (int i = 0; i < 6; ++i) {
        const double angle = kSixth * i - kSixth * 1.5;
        const auto along = [&](double r, double turn) { return Point{r * std::cos(angle + turn), r * std::sin(angle + turn)}; };
        const Point tip = along(kArm, 0.0), knee = along(kBranchAt, 0.0);
        canvas.moveTo(c);
        canvas.lineTo({c.x + tip.x, c.y + tip.y});
        for (const double turn : {-0.85, 0.85}) {
            const Point out = along(kBranch, turn);
            canvas.moveTo({c.x + knee.x, c.y + knee.y});
            canvas.lineTo({c.x + knee.x + out.x, c.y + knee.y + out.y});
        }
    }
    canvas.stroke(pen(colour));
}

// Three sliders, one under the other.
void sliders(Canvas& canvas, Point c, Colour colour) {
    constexpr double kHalf = 7.5, kApart = 5.0, kKnob = 1.9;
    const double knobs[] = {-3.0, 3.2, -0.8};
    for (int i = 0; i < 3; ++i) {
        const double y = c.y + (i - 1) * kApart, x = c.x + knobs[i];
        canvas.moveTo({c.x - kHalf, y});
        canvas.lineTo({x - kKnob, y});
        canvas.moveTo({x + kKnob, y});
        canvas.lineTo({c.x + kHalf, y});
        canvas.stroke(pen(colour));
        canvas.strokeCircle({x, y}, kKnob, pen(colour));
    }
}

// Arrows in the four directions from a cross.
void arrows(Canvas& canvas, Point c, Colour colour) {
    constexpr double kReach = 7.5, kHead = 2.4;
    for (const Point d : {Point{1, 0}, Point{0, 1}, Point{-1, 0}, Point{0, -1}}) {
        const Point tip{c.x + d.x * kReach, c.y + d.y * kReach};
        canvas.moveTo(c);
        canvas.lineTo(tip);
        canvas.moveTo({tip.x - (d.x + d.y) * kHead, tip.y - (d.y + d.x) * kHead});
        canvas.lineTo(tip);
        canvas.lineTo({tip.x - (d.x - d.y) * kHead, tip.y - (d.y - d.x) * kHead});
    }
    canvas.stroke(pen(colour));
}

void cross(Canvas& canvas, Point c, Colour colour) {
    constexpr double kHalf = 4.8;
    canvas.moveTo({c.x - kHalf, c.y - kHalf});
    canvas.lineTo({c.x + kHalf, c.y + kHalf});
    canvas.moveTo({c.x + kHalf, c.y - kHalf});
    canvas.lineTo({c.x - kHalf, c.y + kHalf});
    canvas.stroke(pen(colour));
}

} // namespace

void Toolbar::setPanel(bool panel, bool canHide) {
    _buttons = panel ? std::vector{Button::Move, Button::Hide, Button::Freeze, Button::Settings}
                     : std::vector{Button::Freeze, Button::Settings};
    _canHide = canHide;
}

void Toolbar::place(Size size, double insetRight) {
    const double w = static_cast<double>(_buttons.size()) * (kButton + kGap) - kGap;
    _box = {size.w - insetRight - w, kInset, w, kButton};
}

Rect Toolbar::buttonBox(size_t index) const {
    return {_box.x + static_cast<double>(index) * (kButton + kGap), _box.y, kButton, kButton};
}

std::optional<Toolbar::Button> Toolbar::at(Point p) const {
    for (size_t i = 0; i < _buttons.size(); ++i) {
        if (buttonBox(i).contains(p) && (_buttons[i] != Button::Hide || _canHide)) return _buttons[i];
    }
    return std::nullopt;
}

void Toolbar::draw(Canvas& canvas, const PageColours& colours, bool frozen, std::optional<Button> hovered) const {
    for (size_t i = 0; i < _buttons.size(); ++i) {
        const Button b = _buttons[i];
        const Rect box = buttonBox(i);
        canvas.addRoundedRect(box, 7.0);
        canvas.fill(withAlpha(hovered == b ? mix(colours.window, 0.12, inkOn(colours.window)) : colours.window, 0.88));
        canvas.addRoundedRect(box.inset(0.5, 0.5), 6.5);
        canvas.stroke({colours.line});
        const Point centre{box.midX(), box.midY()};
        const Colour ink = hovered == b ? colours.text : colours.secondary;
        switch (b) {
            case Button::Move: arrows(canvas, centre, ink); break;
            case Button::Hide: cross(canvas, centre, _canHide ? ink : colours.faint); break;
            case Button::Freeze: snowflake(canvas, centre, frozen ? colours.accent : ink); break;
            case Button::Settings: sliders(canvas, centre, ink); break;
        }
    }
}

} // namespace kathos::ui
