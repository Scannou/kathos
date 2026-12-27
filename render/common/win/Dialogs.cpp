//
//  Dialogs.cpp
//  kathos-render
//

#include "Dialogs.h"

#include <utility>

namespace kathos::ui {

namespace {
constexpr const char* kSupportUrl = "https://ko-fi.com/scannou";
}

struct Dialogs::Open {
    PageWindow window{{"Kathos", false, {}, false}};
    DialogPage page;

    Open(const Dialog& dialog, Colour brand, std::function<void(size_t, const std::string&)> answered)
        : page(window, dialog, brand, std::move(answered)) {}
};

void Dialogs::show(const Dialog& dialog, HWND over, std::function<void(size_t, const std::string&)> answered) {
    if (!over || !IsWindow(over)) return;
    _open = std::make_shared<Open>(dialog, _brand(), std::move(answered));
    _open->window.setDark(_dark());
    _open->window.onClosed = [this] { _open.reset(); };
    _open->window.open(_open->page, over, DialogPage::fittingSize(dialog));
}

void Dialogs::updateAppearance() {
    if (_open) _open->window.setDark(_dark());
}

void Dialogs::showAbout(const EditorInfo& info, HWND over) {
    const std::string built = moduleTime();
    Dialog about;
    about.title = "Kathos " + info.title;
    about.text = "Version " + info.version + (built.empty() ? "" : ", built " + built) + "\n" + info.description +
                 "\n\nCopyright © 2026 Scannou. MIT License.";
    about.buttons = {"OK", "Support on Ko-fi"};
    about.mark = true;
    about.link = info.url;
    show(about, over, [](size_t button, const std::string&) {
        if (button == 1) openInSystem(wide(kSupportUrl));
    });
}

struct Dialogs::ForPresets final : PresetDialogs {
    Dialogs* dialogs;
    std::weak_ptr<int> alive;
    HWND over;

    ForPresets(Dialogs& d, HWND o) : dialogs(&d), alive(d._alive), over(o) {}

    void ask(const Dialog& dialog, std::function<void(size_t, const std::string&)> answered) {
        if (!alive.expired()) dialogs->show(dialog, over, std::move(answered));
    }
    void askName(std::function<void(const std::string&)> save) override {
        Dialog d{"Save Preset", "Saves the current settings under this name.", {"Save", "Cancel"}, 1};
        d.field = true;
        ask(d, [save](size_t button, const std::string& typed) {
            if (button == 0) save(typed);
        });
    }
    void confirm(const std::string& message, const std::string& text, const std::string& action,
                 std::function<void()> yes) override {
        ask({message, text, {action, "Cancel"}, 1}, [yes](size_t button, const std::string&) {
            if (button == 0) yes();
        });
    }
    void tellFailure(const std::string& message) override { ask({message, "", {"OK"}}, nullptr); }
    std::string fileManager() const override { return "Explorer"; }
    void showFolder(const std::filesystem::path& folder) override { openInSystem(folder.wstring()); }
};

std::shared_ptr<PresetDialogs> Dialogs::forPresets(HWND over) { return std::make_shared<ForPresets>(*this, over); }

} // namespace kathos::ui
