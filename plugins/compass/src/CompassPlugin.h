//
//  CompassPlugin.h
//  kathos-compass
//
//  Kathos Compass: the audio thread copies every block into a ring buffer; the
//  editor reads it on the display refresh and finds the notes there.
//

#pragma once

#include "CompassModule.h"

#include <kathos/core/AudioRing.h>
#include <kathos/plugin/PluginBase.h>

class CompassPlugin final : public kathos::PluginBase {
public:
    static const clap_plugin_descriptor descriptor;

    explicit CompassPlugin(const clap_host* host);

private:
    void analyze(const float* const* channels, uint32_t channelCount, uint32_t frames) override;
    kathos::AudioRing* history() override { return &_ring; }
    std::unique_ptr<kathos::Editor> createEditor(uint32_t width, uint32_t height) override;
    bool hasEditor() const override { return true; }
    kathos::EditorSizeLimits editorSizeLimits() const override;
    std::string encodeSettings() const override;
    void decodeSettings(std::string_view text) override;

    kathos::AudioRing _ring;
    CompassModule _module;
};

// Entry functions exported by Entry.cpp as clap_entry.
bool kathos_compass_init(const char* pluginPath);
void kathos_compass_deinit();
const void* kathos_compass_get_factory(const char* factoryId);
