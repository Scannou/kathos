//
//  Entry.cpp
//  kathos-waveform
//
//  Compiled into every format target (CLAP, VST3, AUv2, standalone) by
//  clap-wrapper; the plugin itself lives in the kathos-waveform-impl static library.
//

#include <clap/clap.h>

// Defined in WaveformPlugin.cpp. Declared here rather than included so this
// file stays plain C++17 like the wrapper code it is compiled with.
bool kathos_waveform_init(const char* pluginPath);
void kathos_waveform_deinit();
const void* kathos_waveform_get_factory(const char* factoryId);

extern "C" {
const clap_plugin_entry clap_entry{   // exported by its declaration in clap/entry.h
    CLAP_VERSION_INIT,
    kathos_waveform_init,
    kathos_waveform_deinit,
    kathos_waveform_get_factory,
};
}
