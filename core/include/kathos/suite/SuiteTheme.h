//
//  SuiteTheme.h
//  kathos-core
//
//  One theme for every panel of Kathos Suite. The panels list the same
//  themes under the same indices (1 to kThemeCount - 1; 0 is Custom):
//  Kathos Analyzer, Kathos Vectorscope, Kathos Meter, Kathos Tuner, Kathos
//  Compass and Kathos Waveform stamp their colours, Kathos Spectrogram switches to the theme's colour ramp and
//  panel colours.
//  Pure C++, no SDK.
//

#pragma once

#include "kathos/compass/CompassSettings.h"
#include "kathos/meter/MeterSettings.h"
#include "kathos/meter/MeterThemes.h"
#include "kathos/scope/ScopeSettings.h"
#include "kathos/spectrogram/SpectrogramColormaps.h"
#include "kathos/spectrogram/SpectrogramSettings.h"
#include "kathos/spectrum/SpectrumSettings.h"
#include "kathos/tuner/TunerSettings.h"
#include "kathos/waveform/WaveformSettings.h"

namespace kathos::suite {

inline constexpr int kThemeCount = spectrum::kThemeCount;
static_assert(scope::kThemeCount == kThemeCount);
static_assert(meter::kMeterThemeCount == kThemeCount);
static_assert(tuner::kThemeCount == kThemeCount);
static_assert(compass::kThemeCount == kThemeCount);
static_assert(waveform::kThemeCount == kThemeCount);
static_assert(spectrogram::kMapCount - spectrogram::kFirstThemeMap == kThemeCount - 1);

// Menu order and names, as the panels list them.
inline constexpr const int (&kThemeMenuOrder)[kThemeCount] = spectrum::kThemeMenuOrder;
inline const char* themeName(int index) {
    return index > 0 && index < kThemeCount ? spectrum::kThemes[index].name : "Custom";
}

inline int spectrogramMap(int theme) { return spectrogram::kFirstThemeMap + theme - 1; }

// Stamp theme `index` into every panel's settings. No-op for 0 (Custom) or
// an invalid index.
inline void applyTheme(int index, spectrum::SpectrumSettings& spectrum, scope::ScopeSettings& scope,
                       spectrogram::SpectrogramSettings& spectrogram, meter::MeterSettings& meter,
                       tuner::TunerSettings& tuner, compass::CompassSettings& compass,
                       waveform::WaveformSettings& waveform) {
    if (index <= 0 || index >= kThemeCount) return;
    spectrum::applyTheme(spectrum, index);
    scope::applyTheme(scope, index);
    spectrogram::applyColormap(spectrogram, spectrogramMap(index));
    meter::applyTheme(meter, index);
    tuner::applyTheme(tuner, index);
    compass::applyTheme(compass, index);
    waveform::applyTheme(waveform, index);
}

// The theme the analyzers' four panels show, or 0 when they differ or one
// has colours of its own.
inline int sharedTheme(const spectrum::SpectrumSettings& spectrum, const scope::ScopeSettings& scope,
                       const spectrogram::SpectrogramSettings& spectrogram, const meter::MeterSettings& meter) {
    const int theme = spectrum.theme;
    if (theme <= 0 || theme >= kThemeCount) return 0;
    if (scope::themeMatching(scope) != theme) return 0;
    if (spectrogram.colormap != spectrogramMap(theme)) return 0;
    if (meter::themeMatching(meter) != theme) return 0;
    return theme;
}

// The theme every panel shows, or 0.
inline int sharedTheme(const spectrum::SpectrumSettings& spectrum, const scope::ScopeSettings& scope,
                       const spectrogram::SpectrogramSettings& spectrogram, const meter::MeterSettings& meter,
                       const tuner::TunerSettings& tuner, const compass::CompassSettings& compass,
                       const waveform::WaveformSettings& waveform) {
    const int theme = sharedTheme(spectrum, scope, spectrogram, meter);
    if (theme == 0 || tuner::themeMatching(tuner) != theme) return 0;
    if (compass::themeMatching(compass) != theme) return 0;
    return waveform::themeMatching(waveform) == theme ? theme : 0;
}

} // namespace kathos::suite
