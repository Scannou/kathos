//
//  TunerPlugin.h
//  kathos-tuner
//
//  Kathos Tuner: the audio thread copies every block into a ring buffer; the
//  editor reads it on the display refresh and finds the pitch there.
//

#pragma once

#include "TunerModule.h"

#include <kathos/core/AudioRing.h>
#include <kathos/plugin/PluginBase.h>

class TunerPlugin final : public kathos::PluginBase {
public:
    static const clap_plugin_descriptor descriptor;

    explicit TunerPlugin(const clap_host* host);

private:
    void analyze(const float* const* channels, uint32_t channelCount, uint32_t frames) override;
    kathos::AudioRing* history() override { return &_ring; }
    std::unique_ptr<kathos::Editor> createEditor(uint32_t width, uint32_t height) override;
    bool hasEditor() const override { return true; }
    kathos::EditorSizeLimits editorSizeLimits() const override;
    std::string encodeSettings() const override;
    void decodeSettings(std::string_view text) override;

    kathos::AudioRing _ring;
    TunerModule _module;
};

// Entry functions exported by Entry.cpp as clap_entry.
bool kathos_tuner_init(const char* pluginPath);
void kathos_tuner_deinit();
const void* kathos_tuner_get_factory(const char* factoryId);
