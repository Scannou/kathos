//
//  Entry.cpp
//  kathos-scope
//
//  Compiled into every format target (CLAP, VST3, AUv2, standalone) by
//  clap-wrapper; the plugin itself lives in the kathos-scope-impl static library.
//

#include <clap/clap.h>

// Defined in ScopePlugin.cpp. Declared here rather than included so this file
// stays plain C++17 like the wrapper code it is compiled with.
bool kathos_scope_init(const char* pluginPath);
void kathos_scope_deinit();
const void* kathos_scope_get_factory(const char* factoryId);

extern "C" {
const clap_plugin_entry clap_entry{   // exported by its declaration in clap/entry.h
    CLAP_VERSION_INIT,
    kathos_scope_init,
    kathos_scope_deinit,
    kathos_scope_get_factory,
};
}
