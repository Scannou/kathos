//
//  SuiteTheme.h
//  kathos-core
//
//  One theme for every panel of Kathos Suite. The four analyzers list the same
//  themes under the same indices (1 to kThemeCount - 1; 0 is Custom):
//  Kathos Analyzer, Kathos Vectorscope and Kathos Meter stamp their colours, Kathos
//  Spectrogram switches to the theme's colour ramp and panel colours.
//  Pure C++, no SDK.
//

#pragma once

#include "kathos/meter/MeterSettings.h"
#include "kathos/meter/MeterThemes.h"
#include "kathos/scope/ScopeSettings.h"
#include "kathos/spectrogram/SpectrogramColormaps.h"
#include "kathos/spectrogram/SpectrogramSettings.h"
#include "kathos/spectrum/SpectrumSettings.h"

namespace kathos::suite {

inline constexpr int kThemeCount = spectrum::kThemeCount;
static_assert(scope::kThemeCount == kThemeCount);
static_assert(meter::kMeterThemeCount == kThemeCount);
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
                       spectrogram::SpectrogramSettings& spectrogram, meter::MeterSettings& meter) {
    if (index <= 0 || index >= kThemeCount) return;
    spectrum::applyTheme(spectrum, index);
    scope::applyTheme(scope, index);
    spectrogram::applyColormap(spectrogram, spectrogramMap(index));
    meter::applyTheme(meter, index);
}

// The theme all four panels show, or 0 when they differ or one has colours
// of its own.
inline int sharedTheme(const spectrum::SpectrumSettings& spectrum, const scope::ScopeSettings& scope,
                       const spectrogram::SpectrogramSettings& spectrogram, const meter::MeterSettings& meter) {
    const int theme = spectrum.theme;
    if (theme <= 0 || theme >= kThemeCount) return 0;
    if (scope::themeMatching(scope) != theme) return 0;
    if (spectrogram.colormap != spectrogramMap(theme)) return 0;
    if (meter::themeMatching(meter) != theme) return 0;
    return theme;
}

} // namespace kathos::suite
