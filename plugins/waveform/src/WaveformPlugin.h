//
//  WaveformPlugin.h
//  kathos-waveform
//
//  Kathos Waveform: the audio thread copies every block into a ring buffer;
//  the editor reads it on the display refresh and draws it column by column.
//

#pragma once

#include "WaveformModule.h"

#include <kathos/core/AudioRing.h>
#include <kathos/plugin/PluginBase.h>

class WaveformPlugin final : public kathos::PluginBase {
public:
    static const clap_plugin_descriptor descriptor;

    explicit WaveformPlugin(const clap_host* host);

private:
    void analyze(const float* const* channels, uint32_t channelCount, uint32_t frames) override;
    kathos::AudioRing* history() override { return &_ring; }
    std::unique_ptr<kathos::Editor> createEditor(uint32_t width, uint32_t height) override;
    bool hasEditor() const override { return true; }
    kathos::EditorSizeLimits editorSizeLimits() const override;
    std::string encodeSettings() const override;
    void decodeSettings(std::string_view text) override;

    kathos::AudioRing _ring;
    WaveformModule _module;
};

// Entry functions exported by Entry.cpp as clap_entry.
bool kathos_waveform_init(const char* pluginPath);
void kathos_waveform_deinit();
const void* kathos_waveform_get_factory(const char* factoryId);
