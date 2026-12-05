//
//  MeterPlugin.cpp
//  kathos-meter
//

#include "MeterPlugin.h"

#include "MeterEditor.h"

namespace {
    const char* const kFeatures[] = {
        CLAP_PLUGIN_FEATURE_AUDIO_EFFECT,
        CLAP_PLUGIN_FEATURE_ANALYZER,
        CLAP_PLUGIN_FEATURE_MONO,
        CLAP_PLUGIN_FEATURE_STEREO,
        nullptr,
    };
}

const clap_plugin_descriptor MeterPlugin::descriptor{
    .clap_version = CLAP_VERSION_INIT,
    .id = KATHOS_PLUGIN_ID,
    .name = KATHOS_PLUGIN_NAME,
    .vendor = KATHOS_VENDOR,
    .url = KATHOS_PROJECT_URL,
    .manual_url = "",
    .support_url = KATHOS_PROJECT_URL "/issues",
    .version = KATHOS_VERSION,
    .description = "Peak, RMS and loudness meter with an analog VU look",
    .features = kFeatures,
};

MeterPlugin::MeterPlugin(const clap_host* host)
    : PluginBase(&descriptor, host),
      _ring(2, kMeterRingFrames),
      _module(makeMeterModule(*this, _ring)),
      _measurement(_module) {}

void MeterPlugin::analyze(const float* const* channels, uint32_t channelCount, uint32_t frames) {
    _ring.write(channels, channelCount, frames);
}

std::string MeterPlugin::encodeSettings() const {
    return _module.encode();
}

void MeterPlugin::decodeSettings(std::string_view text) {
    _module.decode(text);
    _measurement.settingsChanged();
}

std::unique_ptr<kathos::Editor> MeterPlugin::createEditor(uint32_t width, uint32_t height) {
    return makeMeterEditor(_module, _measurement, width, height);
}

kathos::EditorSizeLimits MeterPlugin::editorSizeLimits() const {
    kathos::EditorSizeLimits limits;
    limits.defaultWidth = 300;
    limits.defaultHeight = 480;
    limits.minWidth = 140;
    limits.minHeight = 120;
    return limits;
}

bool kathos_meter_init(const char*) { return true; }
void kathos_meter_deinit() {}
const void* kathos_meter_get_factory(const char* factoryId) {
    return kathos::SinglePluginFactory<MeterPlugin>::get(factoryId);
}
