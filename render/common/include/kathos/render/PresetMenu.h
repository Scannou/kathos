//
//  PresetMenu.h
//  kathos-render
//
//  The Presets menu shared by the plugins: the factory presets, the user's
//  preset files, save and delete, and the settings new instances start with.
//  Plain C++.
//

#pragma once

#include "kathos/render/Menu.h"
#include "kathos/render/PresetSource.h"

#include <filesystem>
#include <functional>
#include <memory>
#include <string>

namespace kathos::ui {

// What the menu asks the user, in the system's own way. Each call returns at
// once or when the dialog is done, whichever suits the system; the functions
// given run when the user agrees, and never once whoever asked is gone.
class PresetDialogs {
public:
    virtual ~PresetDialogs() = default;

    virtual void askName(std::function<void(const std::string& name)> save) = 0;
    // `action` names the button that agrees.
    virtual void confirm(const std::string& message, const std::string& info, const std::string& action,
                         std::function<void()> yes) = 0;
    virtual void tellFailure(const std::string& message) = 0;
    // The system's file manager, by name, and showing a folder in it.
    virtual std::string fileManager() const = 0;
    virtual void showFolder(const std::filesystem::path& folder) = 0;
};

Menu presetMenu(const PresetSource& source, std::shared_ptr<PresetDialogs> dialogs);

} // namespace kathos::ui
