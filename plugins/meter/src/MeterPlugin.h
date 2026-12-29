//
//  MeterPlugin.h
//  kathos-meter
//
//  Kathos Meter: the audio thread copies every block into a ring buffer; the
//  measurement reads it on the main thread, from a timer and from the
//  editor's display refresh, and the editor draws its readings. In an offline
//  render the measurement reads each block right away.
//

#pragma once

#include "MeterMeasurement.h"
#include "MeterModule.h"

#include <kathos/core/AudioRing.h>
#include <kathos/plugin/PluginBase.h>

class MeterPlugin final : public kathos::PluginBase {
public:
    static const clap_plugin_descriptor descriptor;

    explicit MeterPlugin(const clap_host* host);

private:
    void analyze(const float* const* channels, uint32_t channelCount, uint32_t frames) override;
    kathos::AudioRing* history() override { return &_ring; }
    void analyzeOffline() override { _measurement.update(); }
    std::unique_ptr<kathos::Editor> createEditor(uint32_t width, uint32_t height) override;
    bool hasEditor() const override { return true; }
    kathos::EditorSizeLimits editorSizeLimits() const override;
    std::string encodeSettings() const override;
    void decodeSettings(std::string_view text) override;

    kathos::AudioRing _ring;
    MeterModule _module;
    MeterMeasurement _measurement;
};

// Entry functions exported by Entry.cpp as clap_entry.
bool kathos_meter_init(const char* pluginPath);
void kathos_meter_deinit();
const void* kathos_meter_get_factory(const char* factoryId);
