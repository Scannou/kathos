//
//  SuiteTheme.h
//  p31-core
//
//  One theme for every panel of P31 Suite. The four analyzers list the same
//  themes under the same indices (1 to kThemeCount - 1; 0 is Custom):
//  P31 Spectrum, P31 Scope and P31 Meter stamp their colours, P31
//  Spectrogram switches to the theme's colour ramp and panel colours.
//  Pure C++, no SDK.
//

#pragma once

#include "p31/meter/MeterSettings.h"
#include "p31/meter/MeterThemes.h"
#include "p31/scope/ScopeSettings.h"
#include "p31/spectrogram/SpectrogramColormaps.h"
#include "p31/spectrogram/SpectrogramSettings.h"
#include "p31/spectrum/SpectrumSettings.h"

namespace p31::suite {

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

} // namespace p31::suite
