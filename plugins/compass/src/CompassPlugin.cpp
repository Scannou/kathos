//
//  CompassPlugin.cpp
//  kathos-compass
//

#include "CompassPlugin.h"

#include "CompassEditor.h"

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

const clap_plugin_descriptor CompassPlugin::descriptor{
    .clap_version = CLAP_VERSION_INIT,
    .id = KATHOS_PLUGIN_ID,
    .name = KATHOS_PLUGIN_NAME,
    .vendor = KATHOS_VENDOR,
    .url = KATHOS_PROJECT_URL,
    .manual_url = "",
    .support_url = KATHOS_PROJECT_URL "/issues",
    .version = KATHOS_VERSION,
    .description = "The twelve notes on a wheel: how loud each is and how far off pitch",
    .features = kFeatures,
};

CompassPlugin::CompassPlugin(const clap_host* host)
    : PluginBase(&descriptor, host), _ring(2, kCompassRingFrames), _module(makeCompassModule(*this, _ring)) {}

void CompassPlugin::analyze(const float* const* channels, uint32_t channelCount, uint32_t frames) {
    _ring.write(channels, channelCount, frames);
}

std::string CompassPlugin::encodeSettings() const {
    return _module.encode();
}

void CompassPlugin::decodeSettings(std::string_view text) {
    _module.decode(text);
}

std::unique_ptr<kathos::Editor> CompassPlugin::createEditor(uint32_t width, uint32_t height) {
    return makeCompassEditor(_module, width, height);
}

kathos::EditorSizeLimits CompassPlugin::editorSizeLimits() const {
    kathos::EditorSizeLimits limits;
    limits.defaultWidth = 400;
    limits.defaultHeight = 400;
    limits.minWidth = 160;
    limits.minHeight = 160;
    return limits;
}

bool kathos_compass_init(const char*) { return true; }
void kathos_compass_deinit() {}
const void* kathos_compass_get_factory(const char* factoryId) {
    return kathos::SinglePluginFactory<CompassPlugin>::get(factoryId);
}
