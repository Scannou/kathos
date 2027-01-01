//
//  WaveformSettings.h
//  kathos-core
//
//  Every user setting of Kathos Waveform as one plain value, its ranges, the
//  colour themes, how levels map to heights and how the bands mix into a colour.
//  Nothing here touches any platform API.
//

#pragma once

#include "kathos/core/Appearance.h"
#include "kathos/core/AutoTop.h"
#include "kathos/core/StateCodec.h"
#include "kathos/meter/MeterThemes.h"
#include "kathos/scope/ScopeSettings.h"
#include "kathos/waveform/WaveformEngine.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <iterator>
#include <string>
#include <string_view>

namespace kathos::waveform {

enum LevelScale {
    ScaleLinear = 0,     // height as in the samples
    ScaleDecibels = 1,   // even steps in dB, so that quiet parts show
};

enum ColorMode {
    ColorSingle = 0,
    ColorBands = 1,      // by what is loudest: lows, mids or highs
};

enum Fill {
    FillSolid = 0,       // dimmed outside the RMS level
    FillGlow = 1,        // brightest in the middle, fading out over the RMS level
    FillLayers = 2,      // the lows, mids and highs as waves of their own, one inside the other
};

// --- Ranges ---
constexpr int kScrollSpeeds[] = {15, 30, 60, 120, 240};             // points per second; from 30 on as Kathos Spectrogram
constexpr int kTopLevels[] = {12, 6, 0, -6, -12, -18, -24, -30};    // dBFS at a lane's edge
constexpr int kMinRangeDb = 24;
constexpr int kMaxRangeDb = 96;
constexpr int kMinBrightness = 20;   // less cannot be told from the background
constexpr int kMinLowHz = 40;
constexpr int kMaxLowHz = 1000;
constexpr int kMinHighHz = 1000;
constexpr int kMaxHighHz = 12000;
constexpr int kTextSizes[] = {9, 10, 12, 14};

enum ColorIndex {
    ColorBackground = 0,
    ColorText = 1,    // labels and the grid
    ColorWave = 2,    // the wave in one colour
    ColorOver = 3,    // full scale reached
    ColorLow = 4,
    ColorMid = 5,
    ColorHigh = 6,
    kColorCount = 7,
};
constexpr const char* kColorNames[kColorCount] = {"Background", "Text", "Wave", "Over", "Lows", "Mids", "Highs"};

// --- Themes ---
//
// The same names and order as the other plugins' themes, with Kathos Meter's
// background, text and over colours. The bands are the waveform's own: Kathos
// Vectorscope's are amber, green and blue in most themes, and as the lows fill
// most of a wave, every theme looked the same amber. Here the lows, and the wave
// in one colour, have the theme's main colour (the vectorscope's trace), the mids
// a muted neighbour of it, and the highs an accent that stands out against both.

struct WaveformTheme {
    const char* name;
    uint32_t light[kColorCount];
    uint32_t dark[kColorCount];
};

constexpr int kThemeCount = meter::kMeterThemeCount;
static_assert(scope::kThemeCount == kThemeCount);

struct WaveformBands {
    uint32_t light[kBandCount];   // low, mid, high
    uint32_t dark[kBandCount];
};

inline constexpr WaveformBands kThemeBands[] = {
    {{0xFF1B8A3A, 0xFF759F59, 0xFF976C00}, {0xFF33FF66, 0xFF88CD47, 0xFFFFC861}},   // Custom
    {{0xFF2E7DD1, 0xFF53A2D5, 0xFF9C6800}, {0xFF4DA3F0, 0xFF3689B2, 0xFFF0B866}},   // Default (Blue)
    {{0xFF1B8A3A, 0xFF759F59, 0xFF976C00}, {0xFF33FF66, 0xFF88CD47, 0xFFFFC861}},   // Classic (Green)
    {{0xFF5E81AC, 0xFF7EA2BC, 0xFF8F6F26}, {0xFF88C0D0, 0xFF769FA3, 0xFFEBCB8B}},   // Nord
    {{0xFF8B5CF6, 0xFF8C94FD, 0xFF078396}, {0xFFBD93F9, 0xFF8A82CA, 0xFF8BE9FD}},   // Dracula
    {{0xFFD65D0E, 0xFFDD9150, 0xFF597E70}, {0xFFFE8019, 0xFFBE771D, 0xFF83A598}},   // Gruvbox
    {{0xFF268BD2, 0xFF5AAED6, 0xFF926E06}, {0xFF268BD2, 0xFF0D7196, 0xFFE0B03A}},   // Solarized
    {{0xFF3D59A1, 0xFF7074AD, 0xFFB35711}, {0xFF7AA2F7, 0xFF7980BF, 0xFFFF9E64}},   // Tokyo Night
    {{0xFF8839EF, 0xFF847DF9, 0xFF288579}, {0xFFCBA6F7, 0xFF9A91CC, 0xFF94E2D5}},   // Catppuccin
    {{0xFF4E9A06, 0xFF62B976, 0xFF088395}, {0xFFA6E22E, 0xFF73C268, 0xFF66D9EF}},   // Monokai
    {{0xFFE8551A, 0xFFF6857D, 0xFF7C60BD}, {0xFFFF6B35, 0xFFC75B56, 0xFFB79CFF}},   // Sunset
    {{0xFF1B8A3A, 0xFF759F59, 0xFF966C00}, {0xFF4CFF7C, 0xFF8BCE5C, 0xFFFFC85A}},   // P31 green
    {{0xFFB86A00, 0xFF6B8E12, 0xFF2A8FA8}, {0xFFFFB000, 0xFFCA9F35, 0xFF59CEDF}},   // P3 amber
    {{0xFF3C434B, 0xFF595E64, 0xFF2378C2}, {0xFFE6EDF2, 0xFFC8CCD0, 0xFF6FB7FF}},   // P4 white
    {{0xFF2D6CC0, 0xFF4B92C5, 0xFF847503}, {0xFF6FB7FF, 0xFF579BC3, 0xFFF2E27A}},   // P7 blue
    {{0xFF1B9A44, 0xFF4EB689, 0xFF2B76C3}, {0xFF2FD35A, 0xFF03AD75, 0xFF3B9CFF}},   // Studio
};
static_assert(std::size(kThemeBands) == kThemeCount);

// `meter` holds a meter theme's colours, or its settings' in the same order.
inline void coloursFrom(const uint32_t* meter, const uint32_t* bands, uint32_t* out) {
    out[ColorBackground] = meter[0];
    out[ColorText] = meter[1];
    out[ColorWave] = bands[BandLow];
    out[ColorOver] = meter[4];
    std::copy(bands, bands + kBandCount, out + ColorLow);
}

inline const std::array<WaveformTheme, kThemeCount>& waveformThemes() {
    static const std::array<WaveformTheme, kThemeCount> themes = [] {
        std::array<WaveformTheme, kThemeCount> t{};
        for (int i = 0; i < kThemeCount; ++i) {
            t[i].name = meter::kMeterThemes[i].name;
            coloursFrom(meter::kMeterThemes[i].light, kThemeBands[i].light, t[i].light);
            coloursFrom(meter::kMeterThemes[i].dark, kThemeBands[i].dark, t[i].dark);
        }
        return t;
    }();
    return themes;
}

constexpr int kDefaultTheme = 14;   // P7 blue

struct WaveformSettings {
    int channels = ChannelsLeftRight;
    int scrollSpeed = 120;        // points per second

    // Levels
    int levelScale = ScaleLinear;
    int topDb = 0;                // one of kTopLevels
    bool autoGain = false;        // the top level follows the material instead
    bool showAutoTag = true;      // "AUTO" in the plot's corner while auto gain is on
    int rangeDb = 60;             // from a lane's edge to its middle, in dB
    bool showRms = true;          // the wave dimmed outside its RMS level, where its fill is solid
    bool markOver = true;

    // Colour
    int colorMode = ColorSingle;
    int fill = FillLayers;
    int brightness = 72;          // kMinBrightness-100: of the wave, all its shades
    int lowHz = 140;              // low / mid crossover
    int highHz = 2000;            // mid / high crossover

    // Labels
    bool showLevels = true;       // dB beside the plot
    bool showTimes = true;        // seconds below it
    bool showNames = true;        // L, R, M, S
    bool beatLines = false;       // lines at the bars and beats while the host plays a song
    int gridOpacity = 15;         // 0-100
    int textSize = 10;            // one of kTextSizes

    // Appearance
    int appearance = AppearanceAuto;
    int theme = kDefaultTheme;    // index into waveformThemes(); 0 = custom colors
    uint32_t light[kColorCount] = {0xFFF0F4F9, 0xFF2F3D52, 0xFF2D6CC0, 0xFFD70015, 0xFF2D6CC0, 0xFF4B92C5, 0xFF847503};
    uint32_t dark[kColorCount] = {0xFF0A0E15, 0xFFC4D6EC, 0xFF6FB7FF, 0xFFFF453A, 0xFF6FB7FF, 0xFF579BC3, 0xFFF2E27A};

    // A copy with every value inside the range the controls offer (state
    // loaded from disk is untrusted).
    WaveformSettings sanitized() const {
        WaveformSettings s = *this;
        const auto pick = [](int v, int lo, int hi, int fallback) { return v < lo || v > hi ? fallback : v; };
        const auto oneOf = [](int v, const auto& choices, int fallback) {
            return std::find(std::begin(choices), std::end(choices), v) != std::end(choices) ? v : fallback;
        };
        s.channels = pick(channels, ChannelsLeftRight, ChannelsSide, ChannelsLeftRight);
        s.scrollSpeed = oneOf(scrollSpeed, kScrollSpeeds, 120);
        s.levelScale = pick(levelScale, ScaleLinear, ScaleDecibels, ScaleLinear);
        s.topDb = oneOf(topDb, kTopLevels, 0);
        s.rangeDb = std::clamp(rangeDb, kMinRangeDb, kMaxRangeDb);
        s.colorMode = pick(colorMode, ColorSingle, ColorBands, ColorSingle);
        s.fill = pick(fill, FillSolid, FillLayers, FillLayers);
        s.brightness = std::clamp(brightness, kMinBrightness, 100);
        s.lowHz = std::clamp(lowHz, kMinLowHz, kMaxLowHz);
        s.highHz = std::clamp(highHz, kMinHighHz, kMaxHighHz);
        s.gridOpacity = std::clamp(gridOpacity, 0, 100);
        s.textSize = oneOf(textSize, kTextSizes, 10);
        s.appearance = pick(appearance, AppearanceAuto, AppearanceDark, AppearanceAuto);
        s.theme = pick(theme, 0, kThemeCount - 1, 0);
        return s;
    }
};

// Every field with its state key, for StateWriter / StateReader.
template <class Visitor>
void visitFields(WaveformSettings& s, Visitor&& v) {
    v("channels", s.channels);
    v("scroll_speed", s.scrollSpeed);
    v("level_scale", s.levelScale);
    v("top_db", s.topDb);
    v("auto_gain", s.autoGain);
    v("show_auto_tag", s.showAutoTag);
    v("range_db", s.rangeDb);
    v("show_rms", s.showRms);
    v("mark_over", s.markOver);
    v("color_mode", s.colorMode);
    v("fill", s.fill);
    v("brightness", s.brightness);
    v("low_hz", s.lowHz);
    v("high_hz", s.highHz);
    v("show_levels", s.showLevels);
    v("show_times", s.showTimes);
    v("show_names", s.showNames);
    v("beat_lines", s.beatLines);
    v("grid_opacity", s.gridOpacity);
    v("text_size", s.textSize);
    v("appearance", s.appearance);
    v("theme", s.theme);
    static constexpr const char* kColorKeys[kColorCount] = {"background", "text", "wave", "over", "low", "mid", "high"};
    for (int i = 0; i < kColorCount; ++i) {
        v(std::string("light.") + kColorKeys[i], s.light[i]);
        v(std::string("dark.") + kColorKeys[i], s.dark[i]);
    }
}

// What was saved before there was a fill to choose, up to 0.3.4, had a solid one,
// and up to 0.3.6 the wave was as bright as it gets.
inline void migrateDecoded(std::string_view text, WaveformSettings& s) {
    const StateReader r(text);
    if (!r.has("color_mode")) return;
    if (!r.has("fill")) s.fill = FillSolid;
    if (!r.has("brightness")) s.brightness = 100;
}

inline void applyTheme(WaveformSettings& s, int index) {
    if (index <= 0 || index >= kThemeCount) return;
    const WaveformTheme& t = waveformThemes()[index];
    std::copy(std::begin(t.light), std::end(t.light), s.light);
    std::copy(std::begin(t.dark), std::end(t.dark), s.dark);
    s.theme = index;
}

// The preset whose colors all match `s`, or 0 (Custom) if none does.
inline int themeMatching(const WaveformSettings& s) {
    for (int i = 1; i < kThemeCount; ++i) {
        const WaveformTheme& t = waveformThemes()[i];
        if (std::equal(std::begin(s.light), std::end(s.light), t.light) &&
            std::equal(std::begin(s.dark), std::end(s.dark), t.dark)) {
            return i;
        }
    }
    return 0;
}

inline EngineSettings engineSettings(const WaveformSettings& settings) {
    const WaveformSettings s = settings.sanitized();
    return {s.channels, static_cast<double>(s.lowHz), static_cast<double>(s.highHz)};
}

// --- Levels ---

// How far from a lane's middle (0) to its edge (1, or -1 downwards) a sample is
// drawn. Rises with the sample, so a column's lowest and highest stay so.
class LevelMap {
public:
    LevelMap() = default;
    // `topDb`: the level at a lane's edge, which auto gain moves.
    LevelMap(const WaveformSettings& s, double topDb)
        : _decibels(s.levelScale == ScaleDecibels), _topDb(topDb), _rangeDb(s.rangeDb),
          _gain(std::pow(10.0, -topDb / 20.0)) {}
    explicit LevelMap(const WaveformSettings& s) : LevelMap(s, s.topDb) {}

    double operator()(double sample) const {
        const double size = std::fabs(sample);
        const double at = !_decibels ? size * _gain : size > 0.0 ? ofDb(20.0 * std::log10(size)) : 0.0;
        return std::copysign(std::min(at, 1.0), sample);
    }
    // The same for a level in dBFS; over 1 beyond the edge.
    double ofDb(double db) const {
        return _decibels ? std::max(0.0, (db - _topDb) / _rangeDb + 1.0) : std::pow(10.0, db / 20.0) * _gain;
    }

private:
    bool _decibels = false;
    double _topDb = 0.0, _rangeDb = 60.0;
    double _gain = 1.0;
};

// How auto gain moves the top level, at most to 0 dBFS. It comes down only when
// what is louder has left the plot, `secondsShown` wide: the whole wave is drawn
// to the new level, which would cut that off.
inline AutoTop::Settings autoTopSettings(const WaveformSettings& s, double secondsShown) {
    AutoTop::Settings a = AutoTop::Settings::forDisplay(static_cast<float>(s.rangeDb));
    if (s.levelScale == ScaleLinear) {
        // A lane is only some 20 dB tall to the eye: less headroom, and larger
        // steps for it, so that peaks have as much room to vary (7.5 dB) as in
        // the other analyzers before the level moves. Not so far down that noise
        // fills the lane.
        a.headroomDb = 3.0f;
        a.stepDb = 6.0f;
        a.minTopDb = -36.0f;
    }
    a.holdSeconds = std::max(a.holdSeconds, secondsShown);
    return a;
}

// The loudest peak of a column, in dBFS; -inf for silence.
inline float peakDb(const Column& column, int lanes) {
    float peak = 0.0f;
    for (int i = 0; i < lanes; ++i) peak = std::max({peak, std::fabs(column.lanes[i].min), std::fabs(column.lanes[i].max)});
    return 20.0f * std::log10(peak);
}

// --- Colour ---

// How much of each band's colour goes into a lane's, together 1. Music falls
// off towards the highs, so those count for more; squared, so that the loudest
// band gives the colour and an even mix stays rare.
inline std::array<double, kBandCount> bandShares(const float* power) {
    constexpr double kBoost[kBandCount] = {1.0, 3.0, 10.0};   // 0, 5 and 10 dB
    std::array<double, kBandCount> shares{};
    double sum = 0.0;
    for (int b = 0; b < kBandCount; ++b) {
        const double p = std::max(0.0, static_cast<double>(power[b])) * kBoost[b];
        shares[b] = p * p;
        sum += shares[b];
    }
    if (!(sum > 0.0)) return {0.0, 1.0, 0.0};
    for (double& share : shares) share /= sum;
    return shares;
}

} // namespace kathos::waveform
