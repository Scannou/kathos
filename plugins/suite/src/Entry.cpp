//
//  Entry.cpp
//  kathos-suite
//
//  Compiled into every format target (CLAP, VST3, AUv2, standalone) by
//  clap-wrapper; the plugin itself lives in the kathos-suite-impl static library.
//

#include <clap/clap.h>

// Defined in SuitePlugin.cpp. Declared here rather than included so this file
// stays plain C++17 like the wrapper code it is compiled with.
bool kathos_suite_init(const char* pluginPath);
void kathos_suite_deinit();
const void* kathos_suite_get_factory(const char* factoryId);

extern "C" {
const clap_plugin_entry clap_entry{   // exported by its declaration in clap/entry.h
    CLAP_VERSION_INIT,
    kathos_suite_init,
    kathos_suite_deinit,
    kathos_suite_get_factory,
};
}
