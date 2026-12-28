//
//  PresetFiles.h
//  kathos-core
//
//  What PresetStore needs of the system: where presets go and what a file may
//  be called. One implementation per system (posix/, win/), chosen by the build.
//

#pragma once

#include "kathos/core/PresetStore.h"

#include <filesystem>
#include <string>
#include <string_view>

namespace kathos::preset_files {

// The standard locations for the plugin.
PresetStore standardStore(std::string_view pluginName);

// `name`, already without separators, as the system takes it for a file.
std::string allowedName(std::string name);

// Names are UTF-8 everywhere; a path made of a plain string is not on Windows.
inline std::filesystem::path pathOf(std::string_view utf8) {
    return std::filesystem::path(std::u8string(utf8.begin(), utf8.end()));
}
inline std::string utf8Of(const std::filesystem::path& path) {
    const std::u8string s = path.u8string();
    return std::string(s.begin(), s.end());
}

} // namespace kathos::preset_files
