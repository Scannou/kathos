//
//  Menu.h
//  kathos-render
//
//  A menu as data, as a Form is a settings page: whoever has something to
//  choose from lists it, the system's side shows it. Plain C++.
//

#pragma once

#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace kathos::ui {

struct MenuItem {
    std::string title;           // empty for a line between two groups
    std::function<void()> run;   // none for a heading or a submenu
    bool ticked = false;
    bool enabled = true;
    std::optional<std::vector<MenuItem>> submenu = {};
};

using Menu = std::vector<MenuItem>;

inline MenuItem menuLine() { return {}; }
// The name of the group below it.
inline MenuItem menuHeading(std::string title) { return {std::move(title), nullptr, false, false}; }
inline MenuItem submenu(std::string title, Menu items, bool enabled = true) {
    return {std::move(title), nullptr, false, enabled, std::move(items)};
}

} // namespace kathos::ui
