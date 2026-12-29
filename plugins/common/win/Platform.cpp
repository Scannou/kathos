//
//  Platform.cpp
//  kathos-plugin-common
//

#include "kathos/plugin/Platform.h"

#include <clap/clap.h>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

namespace kathos::platform {

const char* windowApi() { return CLAP_WINDOW_API_WIN32; }

bool editorsSizedInPixels() { return true; }

// As the host's thread sees the screens: 1 in a host that leaves the scaling to
// Windows.
double systemScale() { return GetDpiForSystem() / 96.0; }

// The wrapper offers it on every system, but only its Mac app does it.
bool appsHideTitleBar() { return false; }
const char* thisComputer() { return "this PC"; }
const char* soundSettings() { return "Settings > System > Sound"; }

void appStarts(const char*) {}

} // namespace kathos::platform
