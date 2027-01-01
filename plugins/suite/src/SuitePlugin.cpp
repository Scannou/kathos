//
//  SuitePlugin.cpp
//  kathos-suite
//

#include "SuitePlugin.h"

#include "FactoryPresets.h"
#include "SuiteEditor.h"

#include <kathos/core/PresetStore.h>
#include <kathos/core/StateCodec.h>
#include <kathos/suite/SuiteDividers.h>
#include <kathos/suite/SuiteTheme.h>

#include <algorithm>
#include <type_traits>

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
        std::max({kSpectrumRingFrames, kScopeRingFrames, kSpectrogramRingFrames, kMeterRingFrames, kTunerRingFrames,
                    kCompassRingFrames, kWaveformRingFrames});

    // The panels' settings share the state, each under its own key prefix.
    // The arrangement's keys ("layout.*") have none.
    constexpr const char* kSpectrumKeys = "spectrum.";
    constexpr const char* kScopeKeys = "scope.";
    constexpr const char* kSpectrogramKeys = "spectrogram.";
    constexpr const char* kMeterKeys = "meter.";
    constexpr const char* kTunerKeys = "tuner.";
    constexpr const char* kCompassKeys = "compass.";
    constexpr const char* kWaveformKeys = "waveform.";
    constexpr const char* kPanelKeys[] = {kSpectrumKeys, kScopeKeys, kSpectrogramKeys, kMeterKeys,
                                          kTunerKeys,    kCompassKeys, kWaveformKeys};

    // Whether `text` holds settings of any panel, not only an arrangement.
    // Defaults saved before suite presets existed hold the arrangement only.
    bool hasPanelSettings(std::string_view text) {
        for (const char* prefix : kPanelKeys) {
            if (!kathos::withoutKeyPrefix(text, prefix).empty()) return true;
        }
        return false;
    }

    // The window a new suite opens in, and the Classic preset's.
    constexpr uint32_t kDefaultWidth = 1400;
    constexpr uint32_t kDefaultHeight = 700;
    // At that size the meter's divider in the first preset, which has it for a
    // larger one, is in the line between the panels below.
    constexpr const char* kDefaultMeterFigures = "meter.figures_width=364\n";

    // `text` without the arrangement: the panels' settings only.
    std::string panelSettings(std::string_view text) {
        std::string out;
        for (const char* prefix : kPanelKeys) {
            out += kathos::withKeyPrefix(kathos::withoutKeyPrefix(text, prefix), prefix);
        }
        return out;
    }

    // `text` with `line` ("key=value\n") in place of the one with its key.
    std::string withSetting(std::string text, std::string_view line) {
        const std::string key(line.substr(0, line.find('=') + 1));
        size_t at = text.rfind('\n' + key);
        if (at == std::string::npos) return text.append(line);
        ++at;
        return text.replace(at, text.find('\n', at) + 1 - at, line);
    }

    // Tuner or compass settings in the meter's colours and appearance: both
    // have four, the meter's background, text, level and warning.
    template <class Settings>
    Settings likeMeter(const kathos::meter::MeterSettings& meter) {
        using namespace kathos::meter;
        static_assert(std::size(Settings{}.light) == 4);
        Settings t;
        if constexpr (std::is_same_v<Settings, kathos::tuner::TunerSettings>) {
            // In tune from the level or the cool accent, as the tuner's themes.
            kathos::tuner::tunerColoursFromMeter(meter.light, t.light);
            kathos::tuner::tunerColoursFromMeter(meter.dark, t.dark);
        } else {
            const int from[4] = {ColorBackground, ColorText, ColorLevel, ColorWarning};
            for (int i = 0; i < 4; ++i) {
                t.light[i] = meter.light[from[i]];
                t.dark[i] = meter.dark[from[i]];
            }
        }
        t.theme = themeMatching(t);   // found by ADL in the settings' namespace
        t.appearance = meter.appearance;
        return t;
    }

    // Waveform settings in the other panels' colours: the meter's theme, or its
    // colours with the vectorscope's for the bands.
    kathos::waveform::WaveformSettings likeOthers(const kathos::meter::MeterSettings& meter,
                                                  const kathos::scope::ScopeSettings& scope) {
        kathos::waveform::WaveformSettings w;
        if (const int theme = kathos::meter::themeMatching(meter); theme > 0) {
            kathos::waveform::applyTheme(w, theme);
        } else {
            kathos::waveform::coloursFrom(meter.light, scope.light.bands, w.light);
            kathos::waveform::coloursFrom(meter.dark, scope.dark.bands, w.dark);
            w.light[kathos::waveform::ColorWave] = meter.light[kathos::meter::ColorLevel];
            w.dark[kathos::waveform::ColorWave] = meter.dark[kathos::meter::ColorLevel];
            w.theme = kathos::waveform::themeMatching(w);
        }
        w.appearance = meter.appearance;
        return w;
    }

}

const clap_plugin_descriptor SuitePlugin::descriptor{
    .clap_version = CLAP_VERSION_INIT,
    .id = KATHOS_PLUGIN_ID,
    .name = KATHOS_PLUGIN_NAME,
    .vendor = KATHOS_VENDOR,
    .url = KATHOS_PROJECT_URL,
    .manual_url = "",
    .support_url = KATHOS_PROJECT_URL "/issues",
    .version = KATHOS_VERSION,
    .description = "Spectrum analyzer, vectorscope, spectrogram, level meter, tuner, note wheel and waveform in one window",
    .features = kFeatures,
};

SuitePlugin::SuitePlugin(const clap_host* host)
    : PluginBase(&descriptor, host),
      _ring(2, kRingFrames),
      _spectrum(makeSpectrumModule(*this, _ring)),
      _scope(makeScopeModule(*this, _ring)),
      _spectrogram(makeSpectrogramModule(*this, _ring)),
      _meter(makeMeterModule(*this, _ring)),
      _meterMeasurement(_meter),
      _tuner(makeTunerModule(*this, _ring)),
      _compass(makeCompassModule(*this, _ring)),
      _waveform(makeWaveformModule(*this, _ring)) {}

void SuitePlugin::analyze(const float* const* channels, uint32_t channelCount, uint32_t frames) {
    _ring.write(channels, channelCount, frames);
}

void SuitePlugin::setLayout(const kathos::suite::Layout& layout) {
    _layout = layout;
    layoutChanged();
    settingsEdited();
}

// A hidden panel does no work: the meter only measures while it is shown.
void SuitePlugin::layoutChanged() {
    _meterMeasurement.setRunning(_layout.contains(kathos::suite::PanelMeter));
}

kathos::suite::Layout SuitePlugin::defaultLayout() const {
    kathos::suite::Layout layout;
    layout.decode(PluginBase::defaultSettings());
    return layout;
}

kathos::PresetStore SuitePlugin::presets() const {
    return kathos::PresetStore::forPlugin(name());
}

// The first is what a new suite starts with.
std::vector<std::pair<std::string, std::string>> SuitePlugin::factoryPresets() {
    return {
        // These two for a whole screen, with the waveform.
        {"Vertical, Meter on Top (P3 amber)", std::string(kSuiteLayoutTopMeter) + kSuiteSettingsLongMeter},
        {"Vertical, Meter at the Bottom (P3 amber)", std::string(kSuiteLayoutBottomMeter) + kSuiteSettingsLongMeter},
        {"Horizontal (Monokai)", kSuitePresetHorizontal},
        {"Vertical (P3 amber)", kSuitePresetVertical},
        // The tuner and the compass too.
        {"Vertical, All Panels (P3 amber)", kSuitePresetVerticalAll},
        // The vectorscope over the tuner, the analyzer over the spectrogram,
        // the meter on the right.
        {"Classic (P31 green)", kSuitePresetClassic},
        // Thin enough to sit along the top of the screen, above the DAW.
        {"Thin Strip (Solarized)", kSuitePresetThin},
        {"Thin Strip, Analog VU (Solarized)", kSuitePresetThinVu},
    };
}

void SuitePlugin::applySetup(std::string_view text, uint32_t maxWidth, uint32_t maxHeight) {
    const int appearance[] = {_spectrum.settings().appearance, _scope.settings().appearance,
                              _spectrogram.settings().appearance, _meter.settings().appearance,
                              _tuner.settings().appearance, _compass.settings().appearance,
                              _waveform.settings().appearance};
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
    keep(_tuner, appearance[4]);
    keep(_compass, appearance[5]);
    keep(_waveform, appearance[6]);
    _meterMeasurement.settingsChanged();
    applyEditorSize(text, maxWidth, maxHeight);
    settingsEdited();
}

int SuitePlugin::theme() const {
    return kathos::suite::sharedTheme(_spectrum.settings(), _scope.settings(), _spectrogram.settings(),
                                   _meter.settings(), _tuner.settings(), _compass.settings(), _waveform.settings());
}

void SuitePlugin::applyTheme(int index) {
    auto spectrum = _spectrum.settings();
    auto scope = _scope.settings();
    auto spectrogram = _spectrogram.settings();
    auto meter = _meter.settings();
    auto tuner = _tuner.settings();
    auto compass = _compass.settings();
    auto waveform = _waveform.settings();
    kathos::suite::applyTheme(index, spectrum, scope, spectrogram, meter, tuner, compass, waveform);
    _spectrum.setSettings(spectrum);
    _scope.setSettings(scope);
    _spectrogram.setSettings(spectrogram);
    _meter.setSettings(meter);
    _tuner.setSettings(tuner);
    _compass.setSettings(compass);
    _waveform.setSettings(waveform);
    _meterMeasurement.settingsChanged();
}

std::string SuitePlugin::encodeSettings() const {
    return _layout.encode() + kathos::withKeyPrefix(_spectrum.encode(), kSpectrumKeys) +
           kathos::withKeyPrefix(_scope.encode(), kScopeKeys) +
           kathos::withKeyPrefix(_spectrogram.encode(), kSpectrogramKeys) +
           kathos::withKeyPrefix(_meter.encode(), kMeterKeys) + kathos::withKeyPrefix(_tuner.encode(), kTunerKeys) +
           kathos::withKeyPrefix(_compass.encode(), kCompassKeys) +
           kathos::withKeyPrefix(_waveform.encode(), kWaveformKeys);
}

void SuitePlugin::decodeSettings(std::string_view text) {
    _layout = kathos::suite::Layout();
    _layout.decode(text);
    // As it was seen when it was saved.
    int64_t width = kDefaultWidth, height = kDefaultHeight;
    const kathos::StateReader saved(text);
    saved.get("editor_width", width);
    saved.get("editor_height", height);
    _layout.straighten(static_cast<double>(width), static_cast<double>(height), kathos::suite::SuiteDividers::kSnap);
    _spectrum.decode(kathos::withoutKeyPrefix(text, kSpectrumKeys));
    _scope.decode(kathos::withoutKeyPrefix(text, kScopeKeys));
    _spectrogram.decode(kathos::withoutKeyPrefix(text, kSpectrogramKeys));
    _meter.decode(kathos::withoutKeyPrefix(text, kMeterKeys));
    const std::string tuner = kathos::withoutKeyPrefix(text, kTunerKeys);
    _tuner.decode(tuner);
    const std::string compass = kathos::withoutKeyPrefix(text, kCompassKeys);
    _compass.decode(compass);
    // Saved before the suite had a tuner or a compass (projects, presets,
    // the factory ones): they take the meter's colours and appearance.
    // Through decode: a load, not an edit, so the host is not told.
    if (tuner.empty()) {
        _tuner.decode(kathos::encodeSettings(likeMeter<kathos::tuner::TunerSettings>(_meter.settings())));
    }
    if (compass.empty()) {
        _compass.decode(kathos::encodeSettings(likeMeter<kathos::compass::CompassSettings>(_meter.settings())));
    }
    // Nor did it always have a waveform.
    const std::string waveform = kathos::withoutKeyPrefix(text, kWaveformKeys);
    _waveform.decode(waveform.empty() ? kathos::encodeSettings(likeOthers(_meter.settings(), _scope.settings())) : waveform);
    // One reference for both: the tuner's, unless only the compass was saved.
    // State from before they shared it may hold two.
    if (!tuner.empty() || compass.empty()) {
        auto c = _compass.settings();
        c.referenceTenths = _tuner.settings().referenceTenths;
        _compass.decode(kathos::encodeSettings(c));
    } else {
        auto t = _tuner.settings();
        t.referenceTenths = _compass.settings().referenceTenths;
        _tuner.decode(kathos::encodeSettings(t));
    }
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
    kathos::suite::Layout layout;
    if (!layout.decode(saved)) layout.decode(factory);
    return layout.encode() + withSetting(panelSettings(factory), kDefaultMeterFigures);
}

std::unique_ptr<kathos::Editor> SuitePlugin::createEditor(uint32_t width, uint32_t height) {
    return makeSuiteEditor(*this, width, height);
}

kathos::EditorSizeLimits SuitePlugin::editorSizeLimits() const {
    kathos::EditorSizeLimits limits;
    limits.defaultWidth = kDefaultWidth;
    limits.defaultHeight = kDefaultHeight;
    limits.minWidth = 420;
    limits.minHeight = 240;
    return limits;
}

bool kathos_suite_init(const char*) { return true; }
void kathos_suite_deinit() {}
const void* kathos_suite_get_factory(const char* factoryId) {
    return kathos::SinglePluginFactory<SuitePlugin>::get(factoryId);
}
