//
//  PopupMenu.cpp
//  kathos-render
//

#include "PopupMenu.h"

#include <vector>

namespace kathos::ui {

namespace {

// `runs` gets what the items do; an item's ID is its place there, from 1.
HMENU build(const Menu& items, std::vector<std::function<void()>>& runs) {
    const HMENU menu = CreatePopupMenu();
    for (const MenuItem& item : items) {
        if (item.title.empty()) {
            AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
            continue;
        }
        // An "&" would underline the letter after it.
        std::wstring title = wide(item.title);
        for (size_t at = title.find(L'&'); at != std::wstring::npos; at = title.find(L'&', at + 2)) title.insert(at, 1, L'&');
        UINT flags = MF_STRING | (item.enabled ? MF_ENABLED : MF_GRAYED) | (item.ticked ? MF_CHECKED : MF_UNCHECKED);
        UINT_PTR id = 0;
        if (item.submenu) {
            flags |= MF_POPUP;
            id = reinterpret_cast<UINT_PTR>(build(*item.submenu, runs));
        } else {
            runs.push_back(item.run);
            id = runs.size();
        }
        AppendMenuW(menu, flags, id, title.c_str());
    }
    return menu;
}

} // namespace

std::function<void()> chooseFrom(const Menu& items, HWND window, POINT at, const std::optional<RECT>& under) {
    std::vector<std::function<void()>> runs;
    const HMENU menu = build(items, runs);
    TPMPARAMS around{};
    around.cbSize = sizeof around;
    if (under) {
        around.rcExclude = *under;
        at = {under->left, under->bottom};
    }
    // Without the focus a click elsewhere would not close it.
    SetForegroundWindow(GetAncestor(window, GA_ROOT));
    const BOOL chosen = TrackPopupMenuEx(menu, TPM_RETURNCMD | TPM_NONOTIFY | TPM_RIGHTBUTTON | TPM_VERTICAL, at.x, at.y, window,
                                         under ? &around : nullptr);
    DestroyMenu(menu);   // its submenus too
    const auto index = static_cast<size_t>(chosen);
    return index > 0 && index <= runs.size() ? runs[index - 1] : nullptr;
}

} // namespace kathos::ui
