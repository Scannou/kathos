//
//  Dialogs.h
//  kathos-render
//
//  The dialogs (DialogPage.h) of an editor or of Kathos Suite, one at a time.
//

#pragma once

#include "PageWindow.h"

#include "kathos/render/DialogPage.h"
#include "kathos/render/EditorShell.h"
#include "kathos/render/PresetMenu.h"

#include <functional>
#include <memory>
#include <string>

namespace kathos::ui {

class Dialogs {
public:
    // `brand` and `dark` are asked when a dialog opens.
    Dialogs(std::function<Colour()> brand, std::function<bool()> dark) : _brand(std::move(brand)), _dark(std::move(dark)) {}

    // In place of the one that is up. Over the window `over` is in.
    void show(const Dialog& dialog, HWND over, std::function<void(size_t button, const std::string& typed)> answered);
    void showAbout(const EditorInfo& info, HWND over);
    // The Presets menu's, which open nothing once this is gone.
    std::shared_ptr<PresetDialogs> forPresets(HWND over);
    void updateAppearance();
    void close() { _open.reset(); }

private:
    struct Open;
    struct ForPresets;
    std::function<Colour()> _brand;
    std::function<bool()> _dark;
    std::shared_ptr<Open> _open;
    std::shared_ptr<int> _alive = std::make_shared<int>(0);
};

} // namespace kathos::ui
