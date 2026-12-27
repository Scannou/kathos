//
//  Controls.h
//  kathos-render
//
//  The controls of the pages (Page.h), drawn through the canvas in one look,
//  light or dark. Plain C++.
//

#pragma once

#include "kathos/render/Canvas.h"

#include <string>
#include <vector>

namespace kathos::ui {

struct PageColours {
    Colour window, card, line;               // behind everything; a card and its border
    Colour text, secondary, faint;           // names; explanations; both when not enabled
    Colour control, controlHover;            // a button or popup, and under the mouse
    Colour field;                            // where one types
    Colour accent;                           // what is on

    PageColours(bool dark, Colour brand);
};

inline const Font kPageFont{13.0}, kSmallFont{11.0};

// How a control is drawn.
struct ControlState {
    bool enabled = true;
    bool hover = false;
    bool pressed = false;
    bool primary = false;   // the button that Enter presses
};

void drawButton(Canvas& canvas, const Rect& box, const std::string& title, const PageColours& colours, ControlState state,
                const Font& font = kPageFont, bool chevron = false);
// As wide as its title needs.
double buttonWidth(const std::string& title, const Font& font = kPageFont, bool chevron = false);
void drawPopup(Canvas& canvas, const Rect& box, const std::string& chosen, const PageColours& colours, ControlState state);
void drawCheckbox(Canvas& canvas, const Rect& box, bool on, const PageColours& colours, ControlState state);
// `value` 0..1 along the box. The knob's middle stays kKnobRadius inside it.
inline constexpr double kKnobRadius = 7.0;
void drawSlider(Canvas& canvas, const Rect& box, double value, const PageColours& colours, ControlState state);
void drawField(Canvas& canvas, const Rect& box, const std::string& text, const PageColours& colours, ControlState state);
void drawColourWell(Canvas& canvas, const Rect& box, Colour colour, const PageColours& colours, ControlState state);

// `text` in lines no wider than `width`, broken between words.
std::vector<std::string> wrapText(const std::string& text, const Font& font, double width);
// `text`, or as much of it as fits in `width`, ending in "…".
std::string shortened(const std::string& text, const Font& font, double width);

} // namespace kathos::ui
