//
//  PopupMenu.h
//  kathos-render
//
//  A Menu (Menu.h) as Windows shows it.
//

#pragma once

#include "System.h"

#include "kathos/render/Menu.h"

#include <functional>
#include <optional>

namespace kathos::ui {

// Show `menu` for `window`: at `at` on the screen or, with `under`, below that
// box of the screen (above it without room there). Returns once it is closed,
// with what was chosen; empty for nothing. Meanwhile messages go on, and
// `window` may be gone afterwards.
std::function<void()> chooseFrom(const Menu& menu, HWND window, POINT at, const std::optional<RECT>& under = {});

} // namespace kathos::ui
