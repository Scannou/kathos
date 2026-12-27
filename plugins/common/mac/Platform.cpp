//
//  Platform.cpp
//  kathos-plugin-common
//

#include "kathos/plugin/Platform.h"

#include <clap/clap.h>

#include <cstdlib>
#include <filesystem>
#include <string>
#include <string_view>
#include <system_error>

namespace kathos::platform {

const char* windowApi() { return CLAP_WINDOW_API_COCOA; }

// The views follow the backing scale themselves.
bool editorsSizedInPixels() { return false; }
double systemScale() { return 1.0; }

bool appsHideTitleBar() { return true; }
const char* thisComputer() { return "this Mac"; }
const char* soundSettings() { return "System Settings > Sound"; }

// clap-wrapper saves an app's settings (audio device, input channels, sample
// rate, the plugin's state) in a folder named after the plugin ID. Before the
// rename (0.2.3) the IDs were com.scannou.p31.<plugin>: the old folder is copied
// once.
void appStarts(const char* id) {
    constexpr std::string_view prefix = "com.scannou.kathos.";
    const std::string_view name(id);
    const char* home = std::getenv("HOME");
    if (!home || name.rfind(prefix, 0) != 0) return;
    const std::filesystem::path base =
        std::filesystem::path(home) / "Library" / "Application Support" / "clap-wrapper-standalone";
    // Two plugins were renamed along with the brand.
    std::string plugin(name.substr(prefix.size()));
    if (plugin == "analyzer") plugin = "spectrum";
    else if (plugin == "vectorscope") plugin = "scope";
    const auto from = base / ("com.scannou.p31." + plugin);
    const auto to = base / std::string(name);
    std::error_code ec;
    if (std::filesystem::exists(to, ec) || !std::filesystem::is_directory(from, ec)) return;
    std::filesystem::copy(from, to, std::filesystem::copy_options::recursive, ec);
}

} // namespace kathos::platform
