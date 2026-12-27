//
//  Platform.h
//  kathos-plugin-common
//
//  What PluginBase needs to know of the system it runs on. One implementation
//  per system (mac/, win/), chosen by the build.
//

#pragma once

namespace kathos::platform {

// The kind of window hosts put an editor in: one of CLAP_WINDOW_API_*.
const char* windowApi();

// Hosts give an editor's size in pixels and say how many make a point, which
// systemScale() is until they do. Otherwise they count in points.
bool editorsSizedInPixels();
double systemScale();

// In texts: "this Mac", and where the user finds the system's sound settings.
const char* thisComputer();
const char* soundSettings();

// The apps can hide their window's title bar.
bool appsHideTitleBar();
// The standalone app of the plugin `id` starts, before it loads its settings.
void appStarts(const char* id);

} // namespace kathos::platform
