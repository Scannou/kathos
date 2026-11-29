//
//  SuitePlugin.h
//  p31-suite
//
//  P31 Suite: the spectrum, the scope, the spectrogram and the meter in one
//  window. The audio thread copies every block into one ring buffer; each
//  panel's editor reads it on the display refresh, as in the plugins of
//  their own (the meter's measurement on a timer too, while its panel is
//  shown). The state holds every panel's settings, shown or not, and how the
//  panels are arranged.
//

#pragma once

#include "MeterMeasurement.h"
#include "MeterModule.h"
#include "ScopeModule.h"
#include "SpectrogramModule.h"
#include "SpectrumModule.h"

#include <p31/core/AudioRing.h>
#include <p31/core/PresetStore.h>
#include <p31/plugin/PluginBase.h>
#include <p31/suite/SuiteLayout.h>

#include <string>
#include <string_view>
#include <utility>
#include <vector>

class SuitePlugin final : public p31::PluginBase {
public:
    static const clap_plugin_descriptor descriptor;

    explicit SuitePlugin(const clap_host* host);

    SpectrumModule& spectrum() { return _spectrum; }
    ScopeModule& scope() { return _scope; }
    SpectrogramModule& spectrogram() { return _spectrogram; }
    MeterModule& meter() { return _meter; }
    MeterMeasurement& meterMeasurement() { return _meterMeasurement; }

    // Main thread. Which panels show, and where.
    const p31::suite::Layout& layout() const { return _layout; }
    // Main thread: the editor changed the arrangement.
    void setLayout(const p31::suite::Layout& layout);

    // Main thread. The arrangement new instances start with.
    p31::suite::Layout defaultLayout() const;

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
    p31::PresetStore presets() const;

    bool hasPanels() const override { return true; }

    // Main thread. The theme every panel shows (p31::suite::applyTheme), or 0
    // when they differ.
    int theme() const;
    void applyTheme(int index);

private:
    void analyze(const float* const* channels, uint32_t channelCount, uint32_t frames) override;
    std::unique_ptr<p31::Editor> createEditor(uint32_t width, uint32_t height) override;
    bool hasEditor() const override { return true; }
    p31::EditorSizeLimits editorSizeLimits() const override;
    std::string encodeSettings() const override;
    void decodeSettings(std::string_view text) override;
    std::string defaultSettings() const override;
    void layoutChanged();

    p31::AudioRing _ring;
    SpectrumModule _spectrum;
    ScopeModule _scope;
    SpectrogramModule _spectrogram;
    MeterModule _meter;
    MeterMeasurement _meterMeasurement;
    p31::suite::Layout _layout;
};

// Entry functions exported by Entry.cpp as clap_entry.
bool p31_suite_init(const char* pluginPath);
void p31_suite_deinit();
const void* p31_suite_get_factory(const char* factoryId);
