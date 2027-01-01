//
//  WaveformPlugin.cpp
//  kathos-waveform
//

#include "WaveformPlugin.h"

#include "WaveformEditor.h"

namespace {
    const char* const kFeatures[] = {
        CLAP_PLUGIN_FEATURE_AUDIO_EFFECT,
        CLAP_PLUGIN_FEATURE_ANALYZER,
        CLAP_PLUGIN_FEATURE_MONO,
        CLAP_PLUGIN_FEATURE_STEREO,
        nullptr,
    };
}

const clap_plugin_descriptor WaveformPlugin::descriptor{
    .clap_version = CLAP_VERSION_INIT,
    .id = KATHOS_PLUGIN_ID,
    .name = KATHOS_PLUGIN_NAME,
    .vendor = KATHOS_VENDOR,
    .url = KATHOS_PROJECT_URL,
    .manual_url = "",
    .support_url = KATHOS_PROJECT_URL "/issues",
    .version = KATHOS_VERSION,
    .description = "Scrolling waveform, in one color or colored by frequency",
    .features = kFeatures,
};

WaveformPlugin::WaveformPlugin(const clap_host* host)
    : PluginBase(&descriptor, host), _ring(2, kWaveformRingFrames), _module(makeWaveformModule(*this, _ring)) {}

void WaveformPlugin::analyze(const float* const* channels, uint32_t channelCount, uint32_t frames) {
    _ring.write(channels, channelCount, frames);
}

std::string WaveformPlugin::encodeSettings() const {
    return _module.encode();
}

void WaveformPlugin::decodeSettings(std::string_view text) {
    _module.decode(text);
}

std::unique_ptr<kathos::Editor> WaveformPlugin::createEditor(uint32_t width, uint32_t height) {
    return makeWaveformEditor(_module, width, height);
}

kathos::EditorSizeLimits WaveformPlugin::editorSizeLimits() const {
    kathos::EditorSizeLimits limits;
    limits.defaultWidth = 960;
    limits.defaultHeight = 260;
    limits.minWidth = 200;
    limits.minHeight = 100;
    return limits;
}

bool kathos_waveform_init(const char*) { return true; }
void kathos_waveform_deinit() {}
const void* kathos_waveform_get_factory(const char* factoryId) {
    return kathos::SinglePluginFactory<WaveformPlugin>::get(factoryId);
}
