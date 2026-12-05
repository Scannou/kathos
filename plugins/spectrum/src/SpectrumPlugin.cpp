//
//  SpectrumPlugin.cpp
//  kathos-spectrum
//

#include "SpectrumPlugin.h"

#include "SpectrumEditor.h"

namespace {
    const char* const kFeatures[] = {
        CLAP_PLUGIN_FEATURE_AUDIO_EFFECT,
        CLAP_PLUGIN_FEATURE_ANALYZER,
        CLAP_PLUGIN_FEATURE_MONO,
        CLAP_PLUGIN_FEATURE_STEREO,
        nullptr,
    };
}

const clap_plugin_descriptor SpectrumPlugin::descriptor{
    .clap_version = CLAP_VERSION_INIT,
    .id = KATHOS_PLUGIN_ID,
    .name = KATHOS_PLUGIN_NAME,
    .vendor = KATHOS_VENDOR,
    .url = KATHOS_PROJECT_URL,
    .manual_url = "",
    .support_url = KATHOS_PROJECT_URL "/issues",
    .version = KATHOS_VERSION,
    .description = "Real-time spectrum analyzer",
    .features = kFeatures,
};

SpectrumPlugin::SpectrumPlugin(const clap_host* host)
    : PluginBase(&descriptor, host), _ring(2, kSpectrumRingFrames), _module(makeSpectrumModule(*this, _ring)) {}

void SpectrumPlugin::analyze(const float* const* channels, uint32_t channelCount, uint32_t frames) {
    _ring.write(channels, channelCount, frames);
}

std::string SpectrumPlugin::encodeSettings() const {
    return _module.encode();
}

void SpectrumPlugin::decodeSettings(std::string_view text) {
    _module.decode(text);
}

std::unique_ptr<kathos::Editor> SpectrumPlugin::createEditor(uint32_t width, uint32_t height) {
    return makeSpectrumEditor(_module, width, height);
}

kathos::EditorSizeLimits SpectrumPlugin::editorSizeLimits() const {
    kathos::EditorSizeLimits limits;
    limits.defaultWidth = 960;
    limits.defaultHeight = 540;
    limits.minWidth = 200;
    limits.minHeight = 100;
    return limits;
}

bool kathos_spectrum_init(const char*) { return true; }
void kathos_spectrum_deinit() {}
const void* kathos_spectrum_get_factory(const char* factoryId) {
    return kathos::SinglePluginFactory<SpectrumPlugin>::get(factoryId);
}
