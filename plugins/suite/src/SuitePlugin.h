//
//  SuitePlugin.h
//  kathos-suite
//
//  Kathos Suite: the spectrum, the scope, the spectrogram, the meter, the
//  tuner, the compass and the waveform in one window. The audio thread copies
//  every block into one ring buffer; each panel's editor reads it on the display refresh, as in the plugins of
//  their own (the meter's measurement on a timer too, while its panel is
//  shown). The state holds every panel's settings, shown or not, and how the
//  panels are arranged.
//

#pragma once

#include "CompassModule.h"
#include "MeterMeasurement.h"
#include "MeterModule.h"
#include "ScopeModule.h"
#include "SpectrogramModule.h"
#include "SpectrumModule.h"
#include "TunerModule.h"
#include "WaveformModule.h"

#include <kathos/core/AudioRing.h>
#include <kathos/core/PresetStore.h>
#include <kathos/plugin/PluginBase.h>
#include <kathos/suite/SuiteLayout.h>

#include <string>
#include <string_view>
#include <utility>
#include <vector>

class SuitePlugin final : public kathos::PluginBase {
public:
    static const clap_plugin_descriptor descriptor;

    explicit SuitePlugin(const clap_host* host);

    SpectrumModule& spectrum() { return _spectrum; }
    ScopeModule& scope() { return _scope; }
    SpectrogramModule& spectrogram() { return _spectrogram; }
    MeterModule& meter() { return _meter; }
    MeterMeasurement& meterMeasurement() { return _meterMeasurement; }
    TunerModule& tuner() { return _tuner; }
    CompassModule& compass() { return _compass; }
    WaveformModule& waveform() { return _waveform; }

    // Main thread. Which panels show, and where.
    const kathos::suite::Layout& layout() const { return _layout; }
    // Main thread: the editor changed the arrangement.
    void setLayout(const kathos::suite::Layout& layout);

    // Main thread. The arrangement new instances start with.
    kathos::suite::Layout defaultLayout() const;

    // Main thread. A suite preset: the window size, the arrangement and every
    // panel's settings, as text. Applying one keeps each panel's light / dark
    // appearance, as a panel's own presets do, and takes the window to the
    // preset's size if it has one.
    std::string setup() const { return editorSizeText() + encodeSettings(); }
    // `maxWidth` x `maxHeight` (0: no limit) caps the window size, to fit
    // the screen.
    void applySetup(std::string_view text, uint32_t maxWidth = 0, uint32_t maxHeight = 0);
    // Factory suite presets, the first being what a new suite starts with
    // until the user saves a default of their own.
    static std::vector<std::pair<std::string, std::string>> factoryPresets();
    // User suite presets and the default for new instances.
    kathos::PresetStore presets() const;

    bool hasPanels() const override { return true; }

    // Main thread. The theme every panel shows (kathos::suite::applyTheme), or 0
    // when they differ.
    int theme() const;
    void applyTheme(int index);

private:
    void analyze(const float* const* channels, uint32_t channelCount, uint32_t frames) override;
    kathos::AudioRing* history() override { return &_ring; }
    // Only the meter must not miss a block; it does nothing while hidden.
    void analyzeOffline() override { _meterMeasurement.update(); }
    std::unique_ptr<kathos::Editor> createEditor(uint32_t width, uint32_t height) override;
    bool hasEditor() const override { return true; }
    kathos::EditorSizeLimits editorSizeLimits() const override;
    std::string encodeSettings() const override;
    void decodeSettings(std::string_view text) override;
    std::string defaultSettings() const override;
    void layoutChanged();

    kathos::AudioRing _ring;
    SpectrumModule _spectrum;
    ScopeModule _scope;
    SpectrogramModule _spectrogram;
    MeterModule _meter;
    MeterMeasurement _meterMeasurement;
    TunerModule _tuner;
    CompassModule _compass;
    WaveformModule _waveform;
    kathos::suite::Layout _layout;
};

// Entry functions exported by Entry.cpp as clap_entry.
bool kathos_suite_init(const char* pluginPath);
void kathos_suite_deinit();
const void* kathos_suite_get_factory(const char* factoryId);
