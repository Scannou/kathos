//
//  SpectrogramPlugin.cpp
//  kathos-spectrogram
//

#include "SpectrogramPlugin.h"

#include "SpectrogramEditor.h"

namespace {
    const char* const kFeatures[] = {
        CLAP_PLUGIN_FEATURE_AUDIO_EFFECT,
        CLAP_PLUGIN_FEATURE_ANALYZER,
        CLAP_PLUGIN_FEATURE_MONO,
        CLAP_PLUGIN_FEATURE_STEREO,
        nullptr,
    };
}

const clap_plugin_descriptor SpectrogramPlugin::descriptor{
    .clap_version = CLAP_VERSION_INIT,
    .id = KATHOS_PLUGIN_ID,
    .name = KATHOS_PLUGIN_NAME,
    .vendor = KATHOS_VENDOR,
    .url = KATHOS_PROJECT_URL,
    .manual_url = "",
    .support_url = KATHOS_PROJECT_URL "/issues",
    .version = KATHOS_VERSION,
    .description = "Scrolling spectrogram",
    .features = kFeatures,
};

SpectrogramPlugin::SpectrogramPlugin(const clap_host* host)
    : PluginBase(&descriptor, host), _ring(2, kSpectrogramRingFrames), _module(makeSpectrogramModule(*this, _ring)) {}

void SpectrogramPlugin::analyze(const float* const* channels, uint32_t channelCount, uint32_t frames) {
    _ring.write(channels, channelCount, frames);
}

std::string SpectrogramPlugin::encodeSettings() const {
    return _module.encode();
}

void SpectrogramPlugin::decodeSettings(std::string_view text) {
    _module.decode(text);
}

std::unique_ptr<kathos::Editor> SpectrogramPlugin::createEditor(uint32_t width, uint32_t height) {
    return makeSpectrogramEditor(_module, width, height);
}

kathos::EditorSizeLimits SpectrogramPlugin::editorSizeLimits() const {
    kathos::EditorSizeLimits limits;
    limits.defaultWidth = 960;
    limits.defaultHeight = 540;
    limits.minWidth = 200;
    limits.minHeight = 100;
    return limits;
}

bool kathos_spectrogram_init(const char*) { return true; }
void kathos_spectrogram_deinit() {}
const void* kathos_spectrogram_get_factory(const char* factoryId) {
    return kathos::SinglePluginFactory<SpectrogramPlugin>::get(factoryId);
}
