//
//  EditorPane.h
//  kathos-render
//
//  What Kathos Suite changes of an analyzer's editor in one of its panes.
//

#pragma once

#include "SettingsTabs.h"

#include "kathos/render/Menu.h"
#include "kathos/render/PresetMenu.h"

#include <functional>
#include <memory>
#include <string>

namespace kathos::ui {

struct EditorPane {
    // Its settings are a tab of the suite's, sorted by `order`.
    SettingsTabs* settings = nullptr;
    int order = 0;
    // The panel's Presets item, and what its menu has after its own items.
    std::string presetsTitle;
    std::function<Menu(std::shared_ptr<PresetDialogs>)> items;

    // The toolbar's Hide and the handle that moves the panel.
    std::function<void()> hide;
    std::function<void()> startMove;

    // The suite's dividers are too thin to hit, and its grip lies in a panel's
    // corner: a panel leaves the mouse to them near its edges. The cursor there,
    // null elsewhere; and a press, which returns whether it was theirs. Places
    // are on the screen.
    std::function<LPCWSTR(POINT)> cursorAt;
    std::function<bool(POINT)> press;
};

} // namespace kathos::ui
