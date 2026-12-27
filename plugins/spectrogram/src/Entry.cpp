//
//  Entry.cpp
//  kathos-spectrogram
//
//  Compiled into every format target (CLAP, VST3, AUv2, standalone) by
//  clap-wrapper; the plugin itself lives in the kathos-spectrogram-impl static library.
//

#include <clap/clap.h>

// Defined in SpectrogramPlugin.cpp. Declared here rather than included so this
// file stays plain C++17 like the wrapper code it is compiled with.
bool kathos_spectrogram_init(const char* pluginPath);
void kathos_spectrogram_deinit();
const void* kathos_spectrogram_get_factory(const char* factoryId);

extern "C" {
const clap_plugin_entry clap_entry{   // exported by its declaration in clap/entry.h
    CLAP_VERSION_INIT,
    kathos_spectrogram_init,
    kathos_spectrogram_deinit,
    kathos_spectrogram_get_factory,
};
}
