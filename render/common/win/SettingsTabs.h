//
//  SettingsTabs.h
//  kathos-render
//
//  The window settings pages open in, with a tab per page when it holds several
//  (Kathos Suite: one per shown panel). Its height follows the selected tab, as
//  tall as the page needs, up to the screen; the width is the user's.
//

#pragma once

#include "PageWindow.h"

#include "kathos/render/SettingsPage.h"

#include <functional>
#include <string>
#include <vector>

namespace kathos::ui {

class SettingsTabs {
public:
    // `title` is the window's ("Kathos Analyzer Settings").
    explicit SettingsTabs(const std::string& title);

    // What the pages are made with.
    PageHost& host() { return _window; }

    // Add a page under the tab `title`. Tabs are sorted by `order`. `prepare`
    // runs each time the page is about to be shown (builds its form), `dark`
    // tells its appearance.
    void add(SettingsPage& page, const std::string& title, int order, std::function<void()> prepare,
             std::function<bool()> dark);
    // Remove a page; the window closes when its last one goes.
    void remove(SettingsPage& page);

    // Bring the window up on `page`'s tab, over the window `owner` is in.
    void show(SettingsPage& page, HWND owner);
    bool isShowing(const SettingsPage& page) const { return _window.isOpen() && _selected == &page; }
    void close() { _window.close(); }
    HWND window() const { return _window.window(); }
    // The appearance of the page shown may have changed.
    void updateAppearance();

private:
    struct Tab {
        SettingsPage* page;
        std::string title;
        int order;
        std::function<void()> prepare;
        std::function<bool()> dark;
    };
    Tab* tabOf(const SettingsPage* page);
    void updateTabs();
    void select(size_t index);

    PageWindow _window;
    std::vector<Tab> _tabs;   // in their order
    SettingsPage* _selected = nullptr;
};

} // namespace kathos::ui
