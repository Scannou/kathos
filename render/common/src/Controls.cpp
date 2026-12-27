//
//  Controls.cpp
//  kathos-render
//

#include "kathos/render/Controls.h"

#include "kathos/render/ColourMix.h"
#include "kathos/render/TextBox.h"

#include <algorithm>

namespace kathos::ui {

namespace {

constexpr double kRadius = 5.0;
constexpr double kChevronWidth = 7.0;

Colour grey(double white, double alpha) { return withAlpha(white > 0.5 ? kWhite : kBlack, alpha); }

void fillRounded(Canvas& canvas, const Rect& box, double radius, Colour colour) {
    canvas.addRoundedRect(box, radius);
    canvas.fill(colour);
}

void outline(Canvas& canvas, const Rect& box, double radius, Colour colour) {
    canvas.addRoundedRect(box.inset(0.5, 0.5), radius - 0.5);
    canvas.stroke({colour});
}

Stroke pen(Colour colour, double width) {
    Stroke s{colour, width};
    s.cap = Cap::Round;
    s.join = Join::Round;
    return s;
}

// A "v" around `centre`, or upside down.
void chevron(Canvas& canvas, Point centre, bool up, Colour colour) {
    const double w = kChevronWidth / 2.0, h = up ? -w / 2.0 : w / 2.0;
    canvas.moveTo({centre.x - w, centre.y - h});
    canvas.lineTo({centre.x, centre.y + h});
    canvas.lineTo({centre.x + w, centre.y - h});
    canvas.stroke(pen(colour, 1.3));
}

Colour background(const PageColours& c, ControlState state) {
    if (!state.enabled) return withAlpha(c.control, c.control.a * 0.5);
    return state.hover || state.pressed ? c.controlHover : c.control;
}

} // namespace

PageColours::PageColours(bool dark, Colour brand) : accent(withAlpha(brand, 1.0)) {
    if (dark) {
        window = Colour(0xFF1E1E1Eu);
        card = grey(1, 0.035);
        line = grey(1, 0.12);
        text = grey(1, 0.88);
        secondary = grey(1, 0.60);
        faint = grey(1, 0.28);
        control = grey(1, 0.10);
        controlHover = grey(1, 0.17);
        field = grey(0, 0.30);
    } else {
        window = Colour(0xFFF2F2F2u);
        card = grey(1, 0.55);
        line = grey(0, 0.12);
        text = grey(0, 0.86);
        secondary = grey(0, 0.58);
        faint = grey(0, 0.28);
        control = grey(0, 0.07);
        controlHover = grey(0, 0.12);
        field = kWhite;
    }
}

double buttonWidth(const std::string& title, const Font& font, bool withChevron) {
    return std::ceil(Canvas::textSize(title, font).w) + 20.0 + (withChevron ? kChevronWidth + 5.0 : 0.0);
}

void drawButton(Canvas& canvas, const Rect& box, const std::string& title, const PageColours& colours, ControlState state,
                const Font& font, bool withChevron) {
    const Colour fill = !state.primary ? background(colours, state)
                        : state.hover || state.pressed ? mix(colours.accent, 0.12, inkOn(colours.accent)) : colours.accent;
    fillRounded(canvas, box, kRadius, fill);
    const Colour ink = state.primary ? inkOn(colours.accent) : state.enabled ? colours.text : colours.faint;
    Rect text = box;
    if (withChevron) {
        text.w -= kChevronWidth + 5.0;
        chevron(canvas, {box.maxX() - 10.0 - kChevronWidth / 2.0, box.midY()}, false, ink);
    }
    drawInBox(canvas, title, text.inset(4.0, 0.0), font, ink);
}

void drawPopup(Canvas& canvas, const Rect& box, const std::string& chosen, const PageColours& colours, ControlState state) {
    fillRounded(canvas, box, kRadius, background(colours, state));
    const Colour ink = state.enabled ? colours.text : colours.faint;
    const Rect text{box.x + 12.0, box.y, box.w - 12.0 - 26.0, box.h};
    drawInBox(canvas, shortened(chosen, kPageFont, text.w), text, kPageFont, ink, Align::Left);
    const double x = box.maxX() - 13.0;
    chevron(canvas, {x, box.midY() - 3.5}, true, ink);
    chevron(canvas, {x, box.midY() + 3.5}, false, ink);
}

void drawCheckbox(Canvas& canvas, const Rect& box, bool on, const PageColours& colours, ControlState state) {
    if (!on) {
        fillRounded(canvas, box, 4.0, background(colours, state));
        outline(canvas, box, 4.0, colours.line);
        return;
    }
    const Colour fill = withAlpha(colours.accent, state.enabled ? 1.0 : 0.4);
    fillRounded(canvas, box, 4.0, fill);
    canvas.moveTo({box.x + box.w * 0.24, box.y + box.h * 0.53});
    canvas.lineTo({box.x + box.w * 0.43, box.y + box.h * 0.72});
    canvas.lineTo({box.x + box.w * 0.77, box.y + box.h * 0.29});
    canvas.stroke(pen(inkOn(colours.accent), 1.8));
}

void drawSlider(Canvas& canvas, const Rect& box, double value, const PageColours& colours, ControlState state) {
    constexpr double kTrack = 4.0;
    const double from = box.x + kKnobRadius, to = box.maxX() - kKnobRadius;
    const double x = from + (to - from) * std::clamp(value, 0.0, 1.0);
    const Rect track{box.x, box.midY() - kTrack / 2.0, box.w, kTrack};
    fillRounded(canvas, track, kTrack / 2.0, colours.controlHover);
    if (state.enabled) fillRounded(canvas, {track.x, track.y, x - track.x, track.h}, kTrack / 2.0, colours.accent);
    const double r = state.pressed ? kKnobRadius + 0.5 : kKnobRadius;
    const Rect knob{x - r, box.midY() - r, 2.0 * r, 2.0 * r};
    const Canvas::Scope scope(canvas);
    if (state.enabled) canvas.setShadow({0.0, -0.5, 2.0, grey(0, 0.35)});
    canvas.fillEllipse(knob, state.enabled ? kWhite : mix(colours.window, 0.35, inkOn(colours.window)));
}

void drawField(Canvas& canvas, const Rect& box, const std::string& text, const PageColours& colours, ControlState state) {
    fillRounded(canvas, box, 4.0, colours.field);
    outline(canvas, box, 4.0, state.hover && state.enabled ? colours.secondary : colours.line);
    Font font = kPageFont;
    font.tabularDigits = true;
    drawInBox(canvas, text, box.inset(6.0, 0.0), font, state.enabled ? colours.text : colours.faint, Align::Right);
}

void drawColourWell(Canvas& canvas, const Rect& box, Colour colour, const PageColours& colours, ControlState state) {
    const double radius = box.h / 2.0;
    fillRounded(canvas, box, radius, state.enabled ? colour : withAlpha(colour, colour.a * 0.4));
    outline(canvas, box, radius, state.hover && state.enabled ? colours.secondary : colours.line);
}

std::vector<std::string> wrapText(const std::string& text, const Font& font, double width) {
    std::vector<std::string> lines;
    std::string line;
    double used = 0.0;
    const double space = Canvas::textSize("a a", font).w - Canvas::textSize("aa", font).w;
    size_t at = 0;
    while (at < text.size()) {
        const size_t end = std::min(text.find(' ', at), text.size());
        const std::string word = text.substr(at, end - at);
        at = end + 1;
        if (word.empty()) continue;
        const double w = Canvas::textSize(word, font).w;
        if (!line.empty() && used + space + w > width) {
            lines.push_back(std::move(line));
            line.clear();
        }
        used = line.empty() ? w : used + space + w;
        line += line.empty() ? word : " " + word;
    }
    if (!line.empty()) lines.push_back(std::move(line));
    return lines;
}

std::string shortened(const std::string& text, const Font& font, double width) {
    if (Canvas::textSize(text, font).w <= width) return text;
    std::string cut = text;
    while (!cut.empty()) {
        // A whole UTF-8 character at a time.
        do cut.pop_back();
        while (!cut.empty() && (static_cast<unsigned char>(cut.back()) & 0xC0) == 0x80);
        if (!cut.empty() && static_cast<unsigned char>(cut.back()) >= 0xC0) cut.pop_back();
        if (Canvas::textSize(cut + "…", font).w <= width) break;
    }
    return cut + "…";
}

} // namespace kathos::ui
