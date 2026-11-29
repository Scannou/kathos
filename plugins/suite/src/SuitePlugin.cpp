//
//  SuitePlugin.cpp
//  p31-suite
//

#include "SuitePlugin.h"

#include "FactoryPresets.h"
#include "SuiteEditor.h"

#include <p31/core/PresetStore.h>
#include <p31/core/StateCodec.h>
#include <p31/suite/SuiteTheme.h>

#include <algorithm>

namespace {
    const char* const kFeatures[] = {
        CLAP_PLUGIN_FEATURE_AUDIO_EFFECT,
        CLAP_PLUGIN_FEATURE_ANALYZER,
        CLAP_PLUGIN_FEATURE_MONO,
        CLAP_PLUGIN_FEATURE_STEREO,
        nullptr,
    };

    // One history for every panel: as long as the longest any of them needs.
    constexpr size_t kRingFrames =
        std::max({kSpectrumRingFrames, kScopeRingFrames, kSpectrogramRingFrames, kMeterRingFrames});

    // The panels' settings share the state, each under its own key prefix.
    // The arrangement's keys ("layout.*") have none.
    constexpr const char* kSpectrumKeys = "spectrum.";
    constexpr const char* kScopeKeys = "scope.";
    constexpr const char* kSpectrogramKeys = "spectrogram.";
    constexpr const char* kMeterKeys = "meter.";

    // Whether `text` holds settings of any panel, not only an arrangement.
    // Defaults saved before suite presets existed hold the arrangement only.
    bool hasPanelSettings(std::string_view text) {
        for (const char* prefix : {kSpectrumKeys, kScopeKeys, kSpectrogramKeys, kMeterKeys}) {
            if (!p31::withoutKeyPrefix(text, prefix).empty()) return true;
        }
        return false;
    }

    // The window a new suite opens in, and the Classic preset's.
    constexpr uint32_t kDefaultWidth = 1400;
    constexpr uint32_t kDefaultHeight = 700;

    // Index of P31 green in the panels' theme lists.
    constexpr int kThemeP31Green = 11;

    // `text` without the arrangement: the panels' settings only.
    std::string panelSettings(std::string_view text) {
        std::string out;
        for (const char* prefix : {kSpectrumKeys, kScopeKeys, kSpectrogramKeys, kMeterKeys}) {
            out += p31::withKeyPrefix(p31::withoutKeyPrefix(text, prefix), prefix);
        }
        return out;
    }

    // A suite preset: an arrangement, every panel at its factory settings and
    // one theme for all of them, the meter without its correlation bar.
    std::string themedSetup(const p31::suite::Layout& layout, int theme) {
        p31::spectrum::SpectrumSettings spectrum;
        p31::scope::ScopeSettings scope;
        p31::spectrogram::SpectrogramSettings spectrogram;
        p31::meter::MeterSettings meter;
        p31::suite::applyTheme(theme, spectrum, scope, spectrogram, meter);
        // The scope shows the correlation already.
        meter.showCorrelation = false;
        return layout.encode() + p31::withKeyPrefix(p31::encodeSettings(spectrum), kSpectrumKeys) +
               p31::withKeyPrefix(p31::encodeSettings(scope), kScopeKeys) +
               p31::withKeyPrefix(p31::encodeSettings(spectrogram), kSpectrogramKeys) +
               p31::withKeyPrefix(p31::encodeSettings(meter), kMeterKeys);
    }
}

const clap_plugin_descriptor SuitePlugin::descriptor{
    .clap_version = CLAP_VERSION_INIT,
    .id = P31_PLUGIN_ID,
    .name = P31_PLUGIN_NAME,
    .vendor = P31_VENDOR,
    .url = P31_PROJECT_URL,
    .manual_url = "",
    .support_url = P31_PROJECT_URL "/issues",
    .version = P31_VERSION,
    .description = "Spectrum analyzer, vectorscope, spectrogram and level meter in one window",
    .features = kFeatures,
};

SuitePlugin::SuitePlugin(const clap_host* host)
    : PluginBase(&descriptor, host),
      _ring(2, kRingFrames),
      _spectrum(makeSpectrumModule(*this, _ring)),
      _scope(makeScopeModule(*this, _ring)),
      _spectrogram(makeSpectrogramModule(*this, _ring)),
      _meter(makeMeterModule(*this, _ring)),
      _meterMeasurement(_meter) {}

void SuitePlugin::analyze(const float* const* channels, uint32_t channelCount, uint32_t frames) {
    _ring.write(channels, channelCount, frames);
}

void SuitePlugin::setLayout(const p31::suite::Layout& layout) {
    _layout = layout;
    layoutChanged();
    settingsEdited();
}

// A hidden panel does no work: the meter only measures while it is shown.
void SuitePlugin::layoutChanged() {
    _meterMeasurement.setRunning(_layout.contains(p31::suite::PanelMeter));
}

p31::suite::Layout SuitePlugin::defaultLayout() const {
    p31::suite::Layout layout;
    layout.decode(PluginBase::defaultSettings());
    return layout;
}

p31::PresetStore SuitePlugin::presets() const {
    return p31::PresetStore::forPlugin(name());
}

// The first is what a new suite starts with.
std::vector<std::pair<std::string, std::string>> SuitePlugin::factoryPresets() {
    return {
        {"Horizontal (Monokai)", kSuitePresetHorizontal},
        {"Vertical (P3 amber)", kSuitePresetVertical},
        // The arrangement a suite had before presets, in P31 green: the
        // scope on the left, the spectrum over the spectrogram, the meter on
        // the right.
        {"Classic (P31 green)", p31::PluginBase::editorSizeText(kDefaultWidth, kDefaultHeight) +
                                    themedSetup(p31::suite::Layout(), kThemeP31Green)},
        // Thin enough to sit along the top of the screen, above the DAW.
        {"Thin Strip (Solarized)", kSuitePresetThin},
        {"Thin Strip, Analog VU (Solarized)", kSuitePresetThinVu},
    };
}

void SuitePlugin::applySetup(std::string_view text, uint32_t maxWidth, uint32_t maxHeight) {
    const int appearance[] = {_spectrum.settings().appearance, _scope.settings().appearance,
                              _spectrogram.settings().appearance, _meter.settings().appearance};
    decodeSettings(text);
    const auto keep = [](auto& module, int value) {
        auto s = module.settings();
        s.appearance = value;
        module.setSettings(s);
    };
    keep(_spectrum, appearance[0]);
    keep(_scope, appearance[1]);
    keep(_spectrogram, appearance[2]);
    keep(_meter, appearance[3]);
    _meterMeasurement.settingsChanged();
    applyEditorSize(text, maxWidth, maxHeight);
    settingsEdited();
}

int SuitePlugin::theme() const {
    return p31::suite::sharedTheme(_spectrum.settings(), _scope.settings(), _spectrogram.settings(),
                                   _meter.settings());
}

void SuitePlugin::applyTheme(int index) {
    auto spectrum = _spectrum.settings();
    auto scope = _scope.settings();
    auto spectrogram = _spectrogram.settings();
    auto meter = _meter.settings();
    p31::suite::applyTheme(index, spectrum, scope, spectrogram, meter);
    _spectrum.setSettings(spectrum);
    _scope.setSettings(scope);
    _spectrogram.setSettings(spectrogram);
    _meter.setSettings(meter);
    _meterMeasurement.settingsChanged();
}

std::string SuitePlugin::encodeSettings() const {
    return _layout.encode() + p31::withKeyPrefix(_spectrum.encode(), kSpectrumKeys) +
           p31::withKeyPrefix(_scope.encode(), kScopeKeys) +
           p31::withKeyPrefix(_spectrogram.encode(), kSpectrogramKeys) +
           p31::withKeyPrefix(_meter.encode(), kMeterKeys);
}

void SuitePlugin::decodeSettings(std::string_view text) {
    _layout = p31::suite::Layout();
    _layout.decode(text);
    _spectrum.decode(p31::withoutKeyPrefix(text, kSpectrumKeys));
    _scope.decode(p31::withoutKeyPrefix(text, kScopeKeys));
    _spectrogram.decode(p31::withoutKeyPrefix(text, kSpectrogramKeys));
    _meter.decode(p31::withoutKeyPrefix(text, kMeterKeys));
    _meterMeasurement.settingsChanged();
    layoutChanged();
}

// What the user saved for new instances; else the first factory preset,
// in the arrangement saved before suite presets existed, if there is one.
// The factory preset's window size stays out: it was saved on one screen,
// and a new suite opens at the default size, which fits small ones too.
std::string SuitePlugin::defaultSettings() const {
    const std::string saved = PluginBase::defaultSettings();
    if (hasPanelSettings(saved)) return saved;
    const std::string factory = factoryPresets().front().second;
    p31::suite::Layout layout;
    if (!layout.decode(saved)) layout.decode(factory);
    return layout.encode() + panelSettings(factory);
}

std::unique_ptr<p31::Editor> SuitePlugin::createEditor(uint32_t width, uint32_t height) {
    return makeSuiteEditor(*this, width, height);
}

p31::EditorSizeLimits SuitePlugin::editorSizeLimits() const {
    p31::EditorSizeLimits limits;
    limits.defaultWidth = kDefaultWidth;
    limits.defaultHeight = kDefaultHeight;
    limits.minWidth = 420;
    limits.minHeight = 240;
    return limits;
}

bool p31_suite_init(const char*) { return true; }
void p31_suite_deinit() {}
const void* p31_suite_get_factory(const char* factoryId) {
    return p31::SinglePluginFactory<SuitePlugin>::get(factoryId);
}
