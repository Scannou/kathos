//
//  Toolbar.h
//  kathos-render
//
//  The editor's small toolbar in its top right corner, Freeze and Settings and
//  in a panel of Kathos Suite also the handle that moves it and Hide, drawn through the canvas in the likeness of the Mac's (EditorRootView). It
//  shows while the mouse is over the editor or while frozen. Plain C++.
//

#pragma once

#include "kathos/render/Controls.h"

#include <optional>
#include <vector>

namespace kathos::ui {

class Toolbar {
public:
    enum class Button { Move, Hide, Freeze, Settings };

    // Room from the editor's right edge, to stay clear of labels there.
    static constexpr double kInset = 8.0;

    // It has a panel's buttons too; `canHide`: not for the last panel.
    void setPanel(bool panel, bool canHide);
    // Where it is in an editor of `size`, `insetRight` from its right edge.
    void place(Size size, double insetRight);
    const Rect& box() const { return _box; }
    std::optional<Button> at(Point p) const;

    void draw(Canvas& canvas, const PageColours& colours, bool frozen, std::optional<Button> hovered) const;

private:
    Rect buttonBox(size_t index) const;

    std::vector<Button> _buttons{Button::Freeze, Button::Settings};
    bool _canHide = true;
    Rect _box;
};

} // namespace kathos::ui
