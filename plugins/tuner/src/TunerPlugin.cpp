//
//  TunerPlugin.cpp
//  kathos-tuner
//

#include "TunerPlugin.h"

#include "TunerEditor.h"

namespace {
    const char* const kFeatures[] = {
        CLAP_PLUGIN_FEATURE_AUDIO_EFFECT,
        CLAP_PLUGIN_FEATURE_ANALYZER,
        CLAP_PLUGIN_FEATURE_UTILITY,
        CLAP_PLUGIN_FEATURE_MONO,
        CLAP_PLUGIN_FEATURE_STEREO,
        nullptr,
    };
}

const clap_plugin_descriptor TunerPlugin::descriptor{
    .clap_version = CLAP_VERSION_INIT,
    .id = KATHOS_PLUGIN_ID,
    .name = KATHOS_PLUGIN_NAME,
    .vendor = KATHOS_VENDOR,
    .url = KATHOS_PROJECT_URL,
    .manual_url = "",
    .support_url = KATHOS_PROJECT_URL "/issues",
    .version = KATHOS_VERSION,
    .description = "Chromatic tuner with a pitch history and settled-pitch readout",
    .features = kFeatures,
};

TunerPlugin::TunerPlugin(const clap_host* host)
    : PluginBase(&descriptor, host), _ring(2, kTunerRingFrames), _module(makeTunerModule(*this, _ring)) {}

void TunerPlugin::analyze(const float* const* channels, uint32_t channelCount, uint32_t frames) {
    _ring.write(channels, channelCount, frames);
}

std::string TunerPlugin::encodeSettings() const {
    return _module.encode();
}

void TunerPlugin::decodeSettings(std::string_view text) {
    _module.decode(text);
}

std::unique_ptr<kathos::Editor> TunerPlugin::createEditor(uint32_t width, uint32_t height) {
    return makeTunerEditor(_module, width, height);
}

kathos::EditorSizeLimits TunerPlugin::editorSizeLimits() const {
    kathos::EditorSizeLimits limits;
    limits.defaultWidth = 360;
    limits.defaultHeight = 400;
    limits.minWidth = 160;
    limits.minHeight = 120;
    return limits;
}

bool kathos_tuner_init(const char*) { return true; }
void kathos_tuner_deinit() {}
const void* kathos_tuner_get_factory(const char* factoryId) {
    return kathos::SinglePluginFactory<TunerPlugin>::get(factoryId);
}
