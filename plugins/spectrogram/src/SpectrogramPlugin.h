//
//  SpectrogramPlugin.h
//  kathos-spectrogram
//
//  Kathos Spectrogram: the audio thread copies every block into a ring buffer;
//  the editor reads it on the display refresh, one analysis window per
//  column, as the fb2k component did with the visualisation stream.
//

#pragma once

#include "SpectrogramModule.h"

#include <kathos/core/AudioRing.h>
#include <kathos/plugin/PluginBase.h>

class SpectrogramPlugin final : public kathos::PluginBase {
public:
    static const clap_plugin_descriptor descriptor;

    explicit SpectrogramPlugin(const clap_host* host);

private:
    void analyze(const float* const* channels, uint32_t channelCount, uint32_t frames) override;
    kathos::AudioRing* history() override { return &_ring; }
    std::unique_ptr<kathos::Editor> createEditor(uint32_t width, uint32_t height) override;
    bool hasEditor() const override { return true; }
    kathos::EditorSizeLimits editorSizeLimits() const override;
    std::string encodeSettings() const override;
    void decodeSettings(std::string_view text) override;

    kathos::AudioRing _ring;
    SpectrogramModule _module;
};

// Entry functions exported by Entry.cpp as clap_entry.
bool kathos_spectrogram_init(const char* pluginPath);
void kathos_spectrogram_deinit();
const void* kathos_spectrogram_get_factory(const char* factoryId);
