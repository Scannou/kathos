//
//  SettingsTabs.cpp
//  kathos-render
//

#include "SettingsTabs.h"

#include <algorithm>
#include <utility>

namespace kathos::ui {

namespace {
constexpr double kWidth = 1000.0;   // wide enough for three columns of cards
constexpr Size kSmallest{360.0, 280.0};
} // namespace

SettingsTabs::SettingsTabs(const std::string& title) : _window({title, true, kSmallest, true}) {}

SettingsTabs::Tab* SettingsTabs::tabOf(const SettingsPage* page) {
    const auto it = std::find_if(_tabs.begin(), _tabs.end(), [page](const Tab& t) { return t.page == page; });
    return it == _tabs.end() ? nullptr : &*it;
}

void SettingsTabs::add(SettingsPage& page, const std::string& title, int order, std::function<void()> prepare,
                       std::function<bool()> dark) {
    if (tabOf(&page)) return;
    const auto at = std::find_if(_tabs.begin(), _tabs.end(), [order](const Tab& t) { return t.order > order; });
    _tabs.insert(at, {&page, title, order, std::move(prepare), std::move(dark)});
    updateTabs();
}

void SettingsTabs::remove(SettingsPage& page) {
    const auto it = std::find_if(_tabs.begin(), _tabs.end(), [&page](const Tab& t) { return t.page == &page; });
    if (it == _tabs.end()) return;
    _tabs.erase(it);
    if (_selected == &page) {
        _selected = nullptr;
        // Another tab takes its place; with none left the window goes.
        if (_tabs.empty() || !_window.isOpen()) _window.dropPage();
        else select(0);
    }
    updateTabs();
}

void SettingsTabs::updateTabs() {
    std::vector<std::string> titles;
    for (const Tab& t : _tabs) titles.push_back(t.title);
    for (size_t i = 0; i < _tabs.size(); ++i) {
        _tabs[i].page->setTabs({titles, i, [this](size_t chosen) { select(chosen); }});
    }
}

void SettingsTabs::select(size_t index) {
    if (index >= _tabs.size()) return;
    SettingsPage& page = *_tabs[index].page;
    if (_tabs[index].prepare) _tabs[index].prepare();
    _selected = &page;
    _window.setDark(_tabs[index].dark());
    if (_window.isOpen()) _window.showPage(page, [&page](double width) { return page.fittingHeight(width); });
}

void SettingsTabs::show(SettingsPage& page, HWND owner) {
    const Tab* tab = tabOf(&page);
    if (!tab) return;
    select(static_cast<size_t>(tab - _tabs.data()));
    const double width = PageWindow::widthOnScreen(owner, kWidth);
    _window.open(page, owner, {width, page.fittingHeight(width)});
}

void SettingsTabs::updateAppearance() {
    if (const Tab* tab = tabOf(_selected)) _window.setDark(tab->dark());
}

} // namespace kathos::ui
