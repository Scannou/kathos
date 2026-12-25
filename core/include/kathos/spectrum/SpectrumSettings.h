//
//  SpectrumSettings.h
//  kathos-core (ported from foo_jl_spectrum_mac SpectrumConfig.h / SpectrumThemes.h)
//
//  Every user setting of Kathos Analyzer as one plain value, with the defaults,
//  ranges and color themes of the fb2k component, and the mapping from these
//  friendly values to the analyzer's concrete rates. Nothing here touches any
//  platform API.
//

#pragma once

#include "kathos/core/Appearance.h"
#include "kathos/spectrum/SpectrumAnalyzer.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <string_view>

namespace kathos::spectrum {

// Bar fill styles
enum BarStyle {
    BarStyleSolid = 0,      // Single color
    BarStyleGradient = 1,   // Vertical gradient (bottom -> top)
    BarStyleSpectrum = 2,   // Hue mapped across frequency (low -> high)
};

// How the spectrum is drawn
enum DrawMode {
    DrawModeBars = 0,       // Discrete frequency bars
    DrawModeCurve = 1,      // Continuous curve across all frequencies
};

// What the curve draw mode shows
enum CurveStyle {
    CurveStyleFilled = 0,        // Line over a gradient-filled area
    CurveStyleLine = 1,          // Line only
    CurveStyleColorBars = 2,     // Full-height stripes, brighter where the band is louder
    CurveStyleLineColorBars = 3, // Line, with the stripes filling the area under it
};

enum Orientation {
    OrientationHorizontal = 0,   // Frequency along X, magnitude grows up
    OrientationVertical = 1,     // Frequency along Y, magnitude grows sideways
};

// Which channels the spectrum shows
enum StereoMode {
    StereoMono = 0,     // Mid (L+R)/2 only
    StereoMidSide = 1,  // Mid, plus the side (L-R)/2 as a second line
    StereoLeft = 2,     // Left channel only
    StereoRight = 3,    // Right channel only
    StereoLouder = 4,   // Per frequency, the louder of left and right
};

// --- 1/3-octave bands ---
//
// The ISO 266 1/3-octave bands from 20 Hz to 20 kHz by their nominal names.
// Band i is centred on 1000 * 2^((i - 17) / 3) Hz and spans a sixth of an
// octave either side, so a run of them divides a log axis evenly: the
// analyzer builds exactly these bands from the run's outer edges and count.
inline constexpr const char* kThirdOctaveNames[] = {
    "20",  "25",  "31.5", "40",   "50",   "63",  "80",  "100", "125", "160", "200",
    "250", "315", "400",  "500",  "630",  "800", "1k",  "1k25", "1k6", "2k", "2k5",
    "3k15", "4k", "5k",   "6k3",  "8k",   "10k", "12k5", "16k", "20k"};
constexpr int kThirdOctaveCount = 31;
constexpr int kThirdOctave1k = 17;   // index of the 1 kHz band

inline double thirdOctaveCentreHz(int band) { return 1000.0 * std::pow(2.0, (band - kThirdOctave1k) / 3.0); }

struct ThirdOctaveRange {
    int first = 0;            // index into kThirdOctaveNames
    int count = 0;
    double loHz = 0, hiHz = 0;   // outer band edges
};

// The bands centred within [minHz, maxHz] (with a little slack: the nominal
// "20" is centred on 19.7 Hz), at least four of them.
inline ThirdOctaveRange thirdOctaveRange(double minHz, double maxHz) {
    int first = -1, last = -1;
    for (int i = 0; i < kThirdOctaveCount; ++i) {
        const double fc = thirdOctaveCentreHz(i);
        if (fc < minHz * 0.97 || fc > maxHz * 1.03) continue;
        if (first < 0) first = i;
        last = i;
    }
    if (first < 0) first = last = std::clamp(static_cast<int>(std::round(3.0 * std::log2(minHz / 1000.0))) + kThirdOctave1k,
                                             0, kThirdOctaveCount - 1);
    while (last - first + 1 < 4) {
        if (last < kThirdOctaveCount - 1) ++last;
        else --first;
    }
    ThirdOctaveRange r;
    r.first = first;
    r.count = last - first + 1;
    r.loHz = thirdOctaveCentreHz(first) / std::pow(2.0, 1.0 / 6.0);
    r.hiHz = thirdOctaveCentreHz(last) * std::pow(2.0, 1.0 / 6.0);
    return r;
}

// --- Ranges ---
constexpr int    kBarCountAuto = 0;          // bar count follows the view size
constexpr int    kBarCountThirdOctave = -1;  // the ISO 1/3-octave bands, see thirdOctaveRange()
constexpr double kAutoBarPitch = 2.0;        // Auto bars: points per bar along the frequency axis
constexpr double kCurvePointPitch = 1.0;     // Curve mode: points per curve knot
constexpr int    kMaxBarCount = SpectrumAnalyzer::kMaxBarCount;
constexpr int    kMaxRmsMs = 500;
constexpr int    kMinReleaseDbPerSec = 3;
constexpr int    kMaxReleaseDbPerSec = 60;
constexpr int    kMaxSlopeTenths = 60;
constexpr int    kMinPeakFallDbPerSec = 1;
constexpr int    kMaxPeakFallDbPerSec = 60;
constexpr int    kMaxPeakHoldMs = 2000;    // the peak history grows with the hold time
constexpr int    kMinTopDb = -60;
constexpr int    kMaxTopDb = 0;
constexpr int    kRangeDbChoices[] = {50, 60, 80, 90, 120};
constexpr int    kTextSizes[] = {10, 11, 12, 14};   // axis label size, pt
constexpr int    kLedGlowChoices[] = {0, 250, 500, 1000};   // LED afterglow, ms
constexpr int    kCurveOctaveFractions[] = {0, 24, 12, 6, 3};
constexpr int    kFftSizes[] = {1024, 2048, 4096, 8192, 16384, 32768};

// Colors for one appearance (ARGB, 0xAARRGGBB).
struct SpectrumColors {
    uint32_t bar;
    uint32_t background;
    uint32_t grid;
};

// The last of kThemes, which needs the settings to be declared first.
inline constexpr int kLastTheme = 15;

struct SpectrumSettings {
    // Analysis
    int  fftSize = 4096;
    int  window = WindowHann;
    int  minHz = 20;
    int  maxHz = 20000;
    int  freqScale = FreqScaleLog;
    int  stereoMode = StereoMono;
    int  slopeTenths = 10;         // spectral tilt around 1 kHz, 0.1 dB/octave

    // Motion
    // Smoothing per draw mode: RMS suits a curve, Peak suits bars.
    int  smoothingMode = SmoothingRms;       // Curve
    int  barsSmoothingMode = SmoothingPeak;  // Bars
    int  smoothing = 82;           // attack/decay 0-100 (higher = smoother)
    int  rmsMs = 255;              // RMS power averaging time constant
    int  releaseDbPerSec = 20;     // Peak smoothing: how fast bars fall
    bool shadowFill = true;        // slow-decaying dim fill behind the bars
    int  shadowFallSpeed = 76;     // 0-100 (higher = faster)
    bool peakHold = true;          // falling peak caps / line
    int  peakFallDbPerSec = 12;
    int  peakHoldMs = 1080;
    bool peakHoldForever = false;  // peaks stay until the plot is clicked

    // Display
    int  drawMode = DrawModeCurve;
    int  curveStyle = CurveStyleLineColorBars;
    int  curveOctaveFraction = 24; // curve detail: 0 = full, N = 1/N octave smoothing
    int  colorBarBrightness = 80;  // strength of the loudest color bar, % (10-100)
    int  barCount = kBarCountAuto;
    int  barStyle = BarStyleGradient;
    int  gapPercent = 12;          // gap between bars, % of slot width
    int  orientation = OrientationHorizontal;
    int  topDb = -8;               // level at the top of the display
    bool autoGain = false;         // the top follows the material instead
    bool showAutoTag = true;       // "AUTO" in the plot's corner while auto gain is on
    int  rangeDb = 60;             // dB from the top to the bottom

    // Appearance
    bool showDbGuides = true;
    bool showFreqAxis = true;
    bool showLegend = true;        // Live / Peak hold key in Curve mode
    int  textSize = 11;            // axis label size, one of kTextSizes
    bool ledSegments = false;      // Bars: split into LED segments
    bool showDbUnit = true;        // "dB" after the top dB label
    int  ledGlowMs = 500;          // LED segments: afterglow of a segment the level left; 0 = none
    int  gridOpacity = 32;         // 0-100
    int  appearance = AppearanceAuto;
    int  theme = 14;               // index into kThemes (P7 blue); 0 = custom colors
    SpectrumColors light{0xFF2D6CC0, 0xFFF0F4F9, 0xFF64748A};
    SpectrumColors dark{0xFF6FB7FF, 0xFF0A0E15, 0xFFC4D6EC};

    // A copy with every value inside the range the controls offer (state
    // loaded from disk is untrusted).
    SpectrumSettings sanitized() const {
        SpectrumSettings s = *this;
        const auto pick = [](int v, int lo, int hi, int fallback) { return v < lo || v > hi ? fallback : v; };
        const auto oneOf = [](int v, const auto& choices, int fallback) {
            return std::find(std::begin(choices), std::end(choices), v) != std::end(choices) ? v : fallback;
        };
        s.fftSize = oneOf(fftSize, kFftSizes, 4096);
        s.window = pick(window, WindowHann, WindowBlackmanHarris, WindowHann);
        s.minHz = std::clamp(minHz, 10, 1000);
        s.maxHz = std::clamp(maxHz, s.minHz + 100, 96000);
        s.freqScale = pick(freqScale, FreqScaleLog, FreqScaleSoftLog, FreqScaleLog);
        s.stereoMode = pick(stereoMode, StereoMono, StereoLouder, StereoMono);
        s.slopeTenths = std::clamp(slopeTenths, 0, kMaxSlopeTenths);
        s.smoothingMode = pick(smoothingMode, SmoothingAttackDecay, SmoothingPeak, SmoothingRms);
        s.barsSmoothingMode = pick(barsSmoothingMode, SmoothingAttackDecay, SmoothingPeak, SmoothingPeak);
        s.releaseDbPerSec = std::clamp(releaseDbPerSec, kMinReleaseDbPerSec, kMaxReleaseDbPerSec);
        s.smoothing = std::clamp(smoothing, 0, 100);
        s.rmsMs = std::clamp(rmsMs, 0, kMaxRmsMs);
        s.shadowFallSpeed = std::clamp(shadowFallSpeed, 0, 100);
        s.peakFallDbPerSec = std::clamp(peakFallDbPerSec, kMinPeakFallDbPerSec, kMaxPeakFallDbPerSec);
        s.peakHoldMs = std::clamp(peakHoldMs, 0, kMaxPeakHoldMs);
        s.drawMode = pick(drawMode, DrawModeBars, DrawModeCurve, DrawModeCurve);
        s.curveStyle = pick(curveStyle, CurveStyleFilled, CurveStyleLineColorBars, CurveStyleLineColorBars);
        s.curveOctaveFraction = oneOf(curveOctaveFraction, kCurveOctaveFractions, 24);
        s.colorBarBrightness = std::clamp(colorBarBrightness, 10, 100);
        s.barCount = barCount == kBarCountThirdOctave ? kBarCountThirdOctave
                     : barCount <= kBarCountAuto      ? kBarCountAuto
                                                      : std::clamp(barCount, SpectrumAnalyzer::kMinBarCount, kMaxBarCount);
        s.barStyle = pick(barStyle, BarStyleSolid, BarStyleSpectrum, BarStyleGradient);
        s.gapPercent = std::clamp(gapPercent, 0, 80);
        s.orientation = pick(orientation, OrientationHorizontal, OrientationVertical, OrientationHorizontal);
        s.topDb = std::clamp(topDb, kMinTopDb, kMaxTopDb);
        s.rangeDb = oneOf(rangeDb, kRangeDbChoices, 60);
        s.textSize = oneOf(textSize, kTextSizes, 11);
        s.ledGlowMs = oneOf(ledGlowMs, kLedGlowChoices, 500);
        s.gridOpacity = std::clamp(gridOpacity, 0, 100);
        s.appearance = pick(appearance, AppearanceAuto, AppearanceDark, AppearanceAuto);
        s.theme = pick(theme, 0, kLastTheme, 0);
        return s;
    }

    // The bar count follows the view size ("Auto" bars, or Curve mode).
    bool viewSizedBars() const { return barCount == kBarCountAuto || drawMode == DrawModeCurve; }

    // The smoothing of the current draw mode.
    int activeSmoothingMode() const { return drawMode == DrawModeBars ? barsSmoothingMode : smoothingMode; }
    void setActiveSmoothingMode(int mode) { (drawMode == DrawModeBars ? barsSmoothingMode : smoothingMode) = mode; }

    // Bars on the ISO 1/3-octave bands.
    bool thirdOctaveBars() const { return drawMode == DrawModeBars && barCount == kBarCountThirdOctave; }

    // Curve mode with color bars and no line: no peak line and no legend.
    bool colorBarsOnly() const { return drawMode == DrawModeCurve && curveStyle == CurveStyleColorBars; }
};

// Every field with its state key, for StateWriter / StateReader.
template <class S, class Visitor>
void visitColors(S& c, const char* prefix, Visitor&& v) {
    const std::string p(prefix);
    v(p + "bar", c.bar);
    v(p + "background", c.background);
    v(p + "grid", c.grid);
}

template <class Visitor>
void visitFields(SpectrumSettings& s, Visitor&& v) {
    v("fft_size", s.fftSize);
    v("window", s.window);
    v("min_hz", s.minHz);
    v("max_hz", s.maxHz);
    v("freq_scale", s.freqScale);
    v("stereo_mode", s.stereoMode);
    v("slope_tenths", s.slopeTenths);
    v("smoothing_mode", s.smoothingMode);
    v("bars_smoothing_mode", s.barsSmoothingMode);
    v("smoothing", s.smoothing);
    v("rms_ms", s.rmsMs);
    v("release_db_s", s.releaseDbPerSec);
    v("shadow_fill", s.shadowFill);
    v("shadow_fall_speed", s.shadowFallSpeed);
    v("peak_hold", s.peakHold);
    v("peak_fall_db_s", s.peakFallDbPerSec);
    v("peak_hold_ms", s.peakHoldMs);
    v("peak_hold_forever", s.peakHoldForever);
    v("draw_mode", s.drawMode);
    v("curve_style", s.curveStyle);
    v("curve_octave_fraction", s.curveOctaveFraction);
    v("color_bar_brightness", s.colorBarBrightness);
    v("bar_count", s.barCount);
    v("bar_style", s.barStyle);
    v("gap_percent", s.gapPercent);
    v("orientation", s.orientation);
    v("top_db", s.topDb);
    v("auto_gain", s.autoGain);
    v("show_auto_tag", s.showAutoTag);
    v("range_db", s.rangeDb);
    v("show_db_guides", s.showDbGuides);
    v("show_freq_axis", s.showFreqAxis);
    v("show_legend", s.showLegend);
    v("text_size", s.textSize);
    v("led_segments", s.ledSegments);
    v("led_glow_ms", s.ledGlowMs);
    v("show_db_unit", s.showDbUnit);
    v("grid_opacity", s.gridOpacity);
    v("appearance", s.appearance);
    v("theme", s.theme);
    visitColors(s.light, "light.", v);
    visitColors(s.dark, "dark.", v);
}

// After loading saved settings (StateCodec decodeSettings): settings saved
// before Curve and Bars had their own smoothing keep it for both, so bars
// look as they did. Empty text is a fresh instance: it keeps the defaults.
inline void migrateDecoded(std::string_view text, SpectrumSettings& s) {
    if (!text.empty() && text.find("bars_smoothing_mode=") == std::string_view::npos) {
        s.barsSmoothingMode = s.smoothingMode;
    }
}

// Analyzer settings for these user settings. `viewBarCount` is the count
// that fits the view, used when viewSizedBars().
inline SpectrumAnalyzer::Settings analyzerSettings(const SpectrumSettings& settings, int viewBarCount) {
    const SpectrumSettings u = settings.sanitized();
    SpectrumAnalyzer::Settings s;
    const bool curve = u.drawMode == DrawModeCurve;
    s.barCount = u.viewSizedBars() ? viewBarCount : u.barCount;
    s.octaveFraction = curve ? u.curveOctaveFraction : 0;
    s.fftSize = u.fftSize;
    s.window = u.window;
    s.minHz = u.minHz;
    s.maxHz = u.maxHz;
    s.smoothing = u.smoothing;
    s.smoothingMode = u.activeSmoothingMode();
    s.releaseDbPerSec = static_cast<float>(u.releaseDbPerSec);
    s.rmsMs = u.rmsMs;
    s.side = u.stereoMode == StereoMidSide;
    s.input = u.stereoMode == StereoLeft     ? InputLeft
              : u.stereoMode == StereoRight  ? InputRight
              : u.stereoMode == StereoLouder ? InputLouder
                                             : InputMid;
    s.slopeDbPerOct = static_cast<float>(u.slopeTenths) / 10.0f;
    s.freqScale = u.freqScale;
    if (u.thirdOctaveBars()) {
        const ThirdOctaveRange r = thirdOctaveRange(u.minHz, u.maxHz);
        s.barCount = r.count;
        s.minHz = r.loHz;
        s.maxHz = r.hiHz;
        s.freqScale = FreqScaleLog;
    }
    s.topDb = static_cast<float>(u.topDb);
    s.rangeDb = static_cast<float>(u.rangeDb);

    // Friendly 0-100 / dB-per-second values to rates per 1/60 s frame.
    const double shadowSpeed = u.shadowFallSpeed / 100.0;
    s.shadowFall = static_cast<float>(0.001 + shadowSpeed * 0.0275);
    if (u.activeSmoothingMode() == SmoothingRms && u.rmsMs > 0) {
        // An RMS curve falls at most 10*log10(e)/tau dB/s (power decaying with
        // nothing coming in), slow enough that most fixed shadow rates would
        // fall faster and stay hidden under it. Scale the slider to 15-90 % of
        // that rate so the shadow always trails the curve.
        const double curveFallDbPerSec = 10.0 * std::log10(std::exp(1.0)) / (u.rmsMs / 1000.0);
        const double curveFall = curveFallDbPerSec / 60.0 / u.rangeDb;
        s.shadowFall = static_cast<float>(curveFall * (0.15 + 0.75 * shadowSpeed));
    }
    s.peakFall = static_cast<float>(u.peakFallDbPerSec / 60.0 / u.rangeDb);
    s.peakHoldSec = static_cast<float>(u.peakHoldMs / 1000.0);
    s.peakHoldForever = u.peakHoldForever;
    s.peakHold = u.peakHold && !u.colorBarsOnly();   // nothing drawn: keep no history
    return s;
}

// --- Themes ---
//
// Curated color presets (MiniMeters-style). A theme stamps the bar,
// background and grid colors for both appearances at once. Index 0 is
// "Custom" (applying it changes nothing); real presets start at 1.

struct SpectrumTheme {
    const char* name;
    SpectrumColors light;
    SpectrumColors dark;
};

inline constexpr SpectrumTheme kThemes[] = {
    {"Custom", {0xFF2E7DD1, 0xFFF2F2F2, 0xFF808080}, {0xFF4DA3F0, 0xFF161616, 0xFF909090}},
    {"Default (Blue)", {0xFF2E7DD1, 0xFFF2F2F2, 0xFF808080}, {0xFF4DA3F0, 0xFF141414, 0xFF909090}},
    {"Classic (Green)", {0xFF1B8A3A, 0xFFF4F4F4, 0xFF9AA0A0}, {0xFF33FF66, 0xFF0A0A0A, 0xFF4D4D4D}},
    {"Nord", {0xFF5E81AC, 0xFFECEFF4, 0xFFB0B6C0}, {0xFF88C0D0, 0xFF0E1014, 0xFF4C566A}},
    {"Dracula", {0xFF8B5CF6, 0xFFF8F8F2, 0xFFCFCFD6}, {0xFFBD93F9, 0xFF0F1014, 0xFF44475A}},
    {"Gruvbox", {0xFFD65D0E, 0xFFFBF1C7, 0xFFBDB4A0}, {0xFFFE8019, 0xFF141414, 0xFF504945}},
    {"Solarized", {0xFF268BD2, 0xFFFDF6E3, 0xFF93A1A1}, {0xFF268BD2, 0xFF001014, 0xFF586E75}},
    {"Tokyo Night", {0xFF3D59A1, 0xFFD5D6DB, 0xFFA8AECB}, {0xFF7AA2F7, 0xFF0E0E14, 0xFF414868}},
    {"Catppuccin", {0xFF8839EF, 0xFFEFF1F5, 0xFFBCC0CC}, {0xFFCBA6F7, 0xFF0D0D14, 0xFF45475A}},
    {"Monokai", {0xFF4E9A06, 0xFFF8F8F2, 0xFFC8C8B8}, {0xFFA6E22E, 0xFF141411, 0xFF49483E}},
    {"Sunset", {0xFFE8551A, 0xFFFFF3EC, 0xFFD8B8A0}, {0xFFFF6B35, 0xFF140C08, 0xFF4D3326}},
    // Named after CRT phosphors. Added after the older themes so the theme
    // index saved in existing projects keeps its meaning; the menu lists
    // them first (kThemeMenuOrder). One colour per theme: the level colour,
    // a near-black background tinted towards it, and a pale grid.
    {"P31 green", {0xFF1B8A3A, 0xFFF1F5F2, 0xFF5F7A66}, {0xFF4CFF7C, 0xFF0C120E, 0xFFB8E6C4}},
    {"P3 amber", {0xFFB86A00, 0xFFF7F3EA, 0xFF7D6E55}, {0xFFFFB000, 0xFF130F07, 0xFFE8D4AE}},
    {"P4 white", {0xFF3C434B, 0xFFF4F5F6, 0xFF6E767E}, {0xFFE6EDF2, 0xFF0F1113, 0xFFD5DCE2}},
    {"P7 blue", {0xFF2D6CC0, 0xFFF0F4F9, 0xFF64748A}, {0xFF6FB7FF, 0xFF0A0E15, 0xFFC4D6EC}},
    // Neutral graphite with Kathos Meter's level green.
    {"Studio", {0xFF1B9A44, 0xFFF4F5F7, 0xFF9AA0A6}, {0xFF2FD35A, 0xFF121316, 0xFF4A4E56}},
};

inline constexpr int kThemeCount = static_cast<int>(sizeof(kThemes) / sizeof(kThemes[0]));
// sanitized() checks the theme index against this count.
static_assert(kThemeCount == 16);
static_assert(kLastTheme == kThemeCount - 1);

// Theme menu order: Custom, the phosphors, then the rest.
inline constexpr int kThemeMenuOrder[] = {0, 11, 12, 13, 14, 15, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10};
static_assert(sizeof(kThemeMenuOrder) / sizeof(kThemeMenuOrder[0]) == kThemeCount);

// Stamp a preset's colors into `s`. No-op for 0 (Custom) or an invalid index.
inline void applyTheme(SpectrumSettings& s, int index) {
    if (index <= 0 || index >= kThemeCount) return;
    s.light = kThemes[index].light;
    s.dark = kThemes[index].dark;
    s.theme = index;
}

} // namespace kathos::spectrum
