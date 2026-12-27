//
//  PresetFiles.cpp
//  kathos-core
//

#include "../PresetFiles.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <cwchar>
#include <iterator>

namespace kathos::preset_files {

namespace {

// Windows takes these for devices, whatever follows a dot.
bool isDevice(const std::string& name) {
    std::string stem = name.substr(0, name.find('.'));
    std::transform(stem.begin(), stem.end(), stem.begin(), [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
    static constexpr std::string_view kPlain[] = {"CON", "PRN", "AUX", "NUL"};
    if (std::find(std::begin(kPlain), std::end(kPlain), stem) != std::end(kPlain)) return true;
    return stem.size() == 4 && (stem.starts_with("COM") || stem.starts_with("LPT")) && stem[3] >= '1' && stem[3] <= '9';
}

} // namespace

PresetStore standardStore(std::string_view pluginName) {
    const wchar_t* data = _wgetenv(L"APPDATA");
    if (!data) return PresetStore({}, {});
    const std::filesystem::path folder = std::filesystem::path(data) / "Kathos" / pathOf(PresetStore::cleanName(pluginName));
    return PresetStore(folder / "Presets", folder / (std::string("default") + PresetStore::kExtension));
}

std::string allowedName(std::string name) {
    std::replace_if(name.begin(), name.end(), [](char c) { return std::string_view("?*\"<>|").find(c) != std::string_view::npos; }, '-');
    return isDevice(name) ? "-" + name : name;
}

} // namespace kathos::preset_files
