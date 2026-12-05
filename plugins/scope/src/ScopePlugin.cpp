//
//  ScopePlugin.cpp
//  kathos-scope
//

#include "ScopePlugin.h"

#include "ScopeEditor.h"

namespace {
    const char* const kFeatures[] = {
        CLAP_PLUGIN_FEATURE_AUDIO_EFFECT,
        CLAP_PLUGIN_FEATURE_ANALYZER,
        CLAP_PLUGIN_FEATURE_MONO,
        CLAP_PLUGIN_FEATURE_STEREO,
        nullptr,
    };
}

const clap_plugin_descriptor ScopePlugin::descriptor{
    .clap_version = CLAP_VERSION_INIT,
    .id = KATHOS_PLUGIN_ID,
    .name = KATHOS_PLUGIN_NAME,
    .vendor = KATHOS_VENDOR,
    .url = KATHOS_PROJECT_URL,
    .manual_url = "",
    .support_url = KATHOS_PROJECT_URL "/issues",
    .version = KATHOS_VERSION,
    .description = "Vectorscope with tri-band phase correlation",
    .features = kFeatures,
};

ScopePlugin::ScopePlugin(const clap_host* host)
    : PluginBase(&descriptor, host), _ring(2, kScopeRingFrames), _module(makeScopeModule(*this, _ring)) {}

void ScopePlugin::analyze(const float* const* channels, uint32_t channelCount, uint32_t frames) {
    _ring.write(channels, channelCount, frames);
}

std::string ScopePlugin::encodeSettings() const {
    return _module.encode();
}

void ScopePlugin::decodeSettings(std::string_view text) {
    _module.decode(text);
}

std::unique_ptr<kathos::Editor> ScopePlugin::createEditor(uint32_t width, uint32_t height) {
    return makeScopeEditor(_module, width, height);
}

kathos::EditorSizeLimits ScopePlugin::editorSizeLimits() const {
    kathos::EditorSizeLimits limits;
    limits.defaultWidth = 520;
    limits.defaultHeight = 415;
    return limits;
}

bool kathos_scope_init(const char*) { return true; }
void kathos_scope_deinit() {}
const void* kathos_scope_get_factory(const char* factoryId) {
    return kathos::SinglePluginFactory<ScopePlugin>::get(factoryId);
}
