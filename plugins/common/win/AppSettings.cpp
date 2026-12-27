//
//  AppSettings.cpp
//  kathos-plugin-common
//
//  Only the standalone apps and Kathos Suite have a General settings tab, and
//  neither is built for Windows yet.
//

#include "kathos/plugin/AppSettings.h"

#include "kathos/plugin/Editor.h"

namespace kathos {

std::unique_ptr<AppSettings> makeAppSettings(PluginBase&, Editor&) { return nullptr; }

} // namespace kathos
