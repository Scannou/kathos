//
//  SpectrumPlugin.h
//  kathos-spectrum
//
//  Kathos Analyzer: the audio thread copies every block into a ring buffer; the
//  editor reads it on the display refresh and runs the FFT pipeline there,
//  as the fb2k component did with the visualisation stream.
//

#pragma once

#include "SpectrumModule.h"

#include <kathos/core/AudioRing.h>
#include <kathos/plugin/PluginBase.h>

class SpectrumPlugin final : public kathos::PluginBase {
public:
    static const clap_plugin_descriptor descriptor;

    explicit SpectrumPlugin(const clap_host* host);

private:
    void analyze(const float* const* channels, uint32_t channelCount, uint32_t frames) override;
    kathos::AudioRing* history() override { return &_ring; }
    std::unique_ptr<kathos::Editor> createEditor(uint32_t width, uint32_t height) override;
    bool hasEditor() const override { return true; }
    kathos::EditorSizeLimits editorSizeLimits() const override;
    std::string encodeSettings() const override;
    void decodeSettings(std::string_view text) override;

    kathos::AudioRing _ring;
    SpectrumModule _module;
};

// Entry functions exported by Entry.cpp as clap_entry.
bool kathos_spectrum_init(const char* pluginPath);
void kathos_spectrum_deinit();
const void* kathos_spectrum_get_factory(const char* factoryId);
