//
//  Menu.h
//  kathos-render
//
//  Menu items as data, as a Form is a settings page: an editor lists its own,
//  the system's side shows them. Plain C++.
//

#pragma once

#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace kathos::ui {

struct MenuItem {
    std::string title;   // empty for a line between two groups
    std::function<void()> run;
    bool ticked = false;
};

using Menu = std::vector<MenuItem>;

inline MenuItem menuLine() { return {}; }

} // namespace kathos::ui
