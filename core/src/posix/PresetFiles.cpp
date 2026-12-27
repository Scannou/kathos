//
//  PresetFiles.cpp
//  kathos-core
//

#include "../PresetFiles.h"

#include <cstdlib>

namespace kathos::preset_files {

PresetStore standardStore(std::string_view pluginName) {
    const char* home = std::getenv("HOME");
    if (!home) return PresetStore({}, {});
    return PresetStore::inLibrary(std::filesystem::path(home) / "Library", pluginName);
}

std::string allowedName(std::string name) { return name; }

} // namespace kathos::preset_files
