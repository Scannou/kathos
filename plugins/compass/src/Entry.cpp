//
//  Entry.cpp
//  kathos-compass
//
//  Compiled into every format target (CLAP, VST3, AUv2, standalone) by
//  clap-wrapper; the plugin itself lives in the kathos-compass-impl static library.
//

#include <clap/clap.h>

// Defined in CompassPlugin.cpp. Declared here rather than included so this file
// stays plain C++17 like the wrapper code it is compiled with.
bool kathos_compass_init(const char* pluginPath);
void kathos_compass_deinit();
const void* kathos_compass_get_factory(const char* factoryId);

extern "C" {
const clap_plugin_entry clap_entry{   // exported by its declaration in clap/entry.h
    CLAP_VERSION_INIT,
    kathos_compass_init,
    kathos_compass_deinit,
    kathos_compass_get_factory,
};
}
