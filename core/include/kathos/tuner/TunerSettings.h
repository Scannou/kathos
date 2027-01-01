//
//  TunerSettings.h
//  kathos-core
//
//  Every user setting of Kathos Tuner as one plain value, its ranges, the
//  colour themes and the mapping to the engine's settings. Nothing here
//  touches any platform API.
//

#pragma once

#include "kathos/core/Appearance.h"
#include "kathos/meter/MeterThemes.h"
#include "kathos/pitch/Notes.h"
#include "kathos/tuner/TunerEngine.h"
#include "kathos/tuner/TunerScale.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <iterator>
#include <string>

namespace kathos::tuner {

enum class View : int {
    NeedleAndHistory = 0,   // the needle above, the history below
    Needle = 1,
    History = 2,
};

// Where the history sits beside the needle (View::NeedleAndHistory).
enum class HistorySide : int {
    Below = 0,
    Above = 1,
    Left = 2,
    Right = 3,
};

// Which value the needle view shows large.
enum class MainReadout : int {
    Live = 0,      // where the pitch is now; settled under it
    Settled = 1,   // where the note settles; live under it
};

enum class Response : int {
    Fast = 0,
    Normal = 1,
    Smooth = 2,
};

// The needle's smoothing time constant per Response, seconds.
constexpr double kResponseSeconds[] = {0.03, 0.08, 0.2};

// --- Ranges ---
constexpr int kMinReferenceTenths = 4000;   // A4 = 400.0 Hz
constexpr int kMaxReferenceTenths = 4800;
constexpr int kDefaultReferenceTenths = 4400;
constexpr int kLowestChoices[] = {25, 40, 60, 120};   // Hz: below A0, E1, C2, C3
constexpr int kHighestHz = 4400;                      // a little above C8
constexpr int kMinToleranceCents = 1;
constexpr int kMaxToleranceCents = 10;
constexpr int kMinGateDb = -80;
constexpr int kMaxGateDb = -20;
constexpr int kHistoryChoices[] = {5, 10, 20, 30};    // seconds shown
constexpr int kTextSizes[] = {9, 10, 12, 14};   // readouts and labels, pt at Medium (10); as Kathos Vectorscope

// The four colours of one appearance.
enum ColorIndex {
    ColorBackground = 0,
    ColorText = 1,     // note names, scale, readouts
    ColorInTune = 2,   // needle and line within the tolerance
    ColorOff = 3,      // outside it
    kColorCount = 4,
};
constexpr const char* kColorNames[kColorCount] = {"Background", "Text", "In tune", "Off pitch"};

// --- Themes ---
//
// The same names and order as the other plugins' themes (Kathos Suite puts
// every panel on one): Kathos Meter's background and text, its warning
// colour for off pitch, and for in tune its level colour, unless that is
// too close in hue to the warning colour to tell apart at a glance (P3
// amber: deep amber against pale amber); then its cool accent (the
// loudness colour, the Vectorscope's high band).

// Hues closer than this (degrees) do not tell in tune from off pitch.
constexpr double kMinInTuneHueGap = 30.0;

// Hue of an ARGB colour in degrees, or -1 for a grey (no hue to compare).
inline double hueOf(uint32_t argb) {
    const double r = ((argb >> 16) & 0xFF) / 255.0, g = ((argb >> 8) & 0xFF) / 255.0, b = (argb & 0xFF) / 255.0;
    const double mx = std::max({r, g, b}), mn = std::min({r, g, b}), d = mx - mn;
    if (d < 0.15) return -1.0;
    double h = mx == r ? std::fmod((g - b) / d, 6.0) : mx == g ? (b - r) / d + 2.0 : (r - g) / d + 4.0;
    h *= 60.0;
    return h < 0.0 ? h + 360.0 : h;
}

// Whether two colours differ in hue enough to tell apart (a grey always does).
inline bool distinctHues(uint32_t a, uint32_t b) {
    const double ha = hueOf(a), hb = hueOf(b);
    if (ha < 0.0 || hb < 0.0) return true;
    const double gap = std::fabs(ha - hb);
    return std::min(gap, 360.0 - gap) >= kMinInTuneHueGap;
}

// A tuner's four colours from a meter's six (background, text, level,
// warning, over, loudness).
inline void tunerColoursFromMeter(const uint32_t meter[6], uint32_t out[4]) {
    out[0] = meter[0];
    out[1] = meter[1];
    out[2] = distinctHues(meter[2], meter[3]) ? meter[2] : meter[5];
    out[3] = meter[3];
}

struct TunerTheme {
    const char* name;
    uint32_t light[kColorCount];
    uint32_t dark[kColorCount];
};

constexpr int kThemeCount = meter::kMeterThemeCount;

inline const std::array<TunerTheme, kThemeCount>& tunerThemes() {
    static const std::array<TunerTheme, kThemeCount> themes = [] {
        std::array<TunerTheme, kThemeCount> t{};
        for (int i = 0; i < kThemeCount; ++i) {
            const meter::MeterTheme& m = meter::kMeterThemes[i];
            t[i].name = m.name;
            tunerColoursFromMeter(m.light, t[i].light);
            tunerColoursFromMeter(m.dark, t[i].dark);
        }
        return t;
    }();
    return themes;
}

constexpr int kDefaultTheme = meter::kDefaultMeterTheme;   // Classic (Green)

struct TunerSettings {
    int view = static_cast<int>(View::NeedleAndHistory);
    int referenceTenths = kDefaultReferenceTenths;   // A4, tenths of a Hz
    int lowestHz = 25;                              // one of kLowestChoices: down to A0, for 808s and sub bass
    int toleranceCents = 3;                         // in tune within +/- this
    int accidentals = static_cast<int>(pitch::Accidentals::Sharps);
    int response = static_cast<int>(Response::Normal);
    int gateDb = -48;                               // quieter input is ignored
    int historySeconds = 10;                        // one of kHistoryChoices
    int historySide = static_cast<int>(HistorySide::Below);
    bool showSettled = true;                        // settled pitch readout and labels
    bool showHz = true;                             // the frequency under the note
    int mainReadout = static_cast<int>(MainReadout::Live);
    int textSize = 10;                              // one of kTextSizes
    int needleScale = static_cast<int>(NeedleScale::Fine);     // a few cents off reads clearly, as the Compass's lean
    int historyShows = static_cast<int>(HistoryShows::Tuning);
    bool everyNote = true;                          // the bass line: the black keys' names too
    int historyScale = static_cast<int>(HistoryScale::Auto);
    int historyDetail = static_cast<int>(HistoryDetail::Clean);

    // Appearance
    int appearance = AppearanceAuto;
    int theme = kDefaultTheme;   // index into tunerThemes(); 0 = custom colors
    uint32_t light[kColorCount] = {0xFFF4F4F4, 0xFF30353B, 0xFF1B8A3A, 0xFFB86A00};
    uint32_t dark[kColorCount] = {0xFF0A0A0A, 0xFFC9CED4, 0xFF33FF66, 0xFFFFB000};

    // A copy with every value inside the range the controls offer (state
    // loaded from disk is untrusted).
    TunerSettings sanitized() const {
        TunerSettings s = *this;
        const auto pick = [](int v, int lo, int hi, int fallback) { return v < lo || v > hi ? fallback : v; };
        const auto oneOf = [](int v, const auto& choices, int fallback) {
            return std::find(std::begin(choices), std::end(choices), v) != std::end(choices) ? v : fallback;
        };
        s.view = pick(view, 0, static_cast<int>(View::History), 0);
        s.referenceTenths = std::clamp(referenceTenths, kMinReferenceTenths, kMaxReferenceTenths);
        s.lowestHz = oneOf(lowestHz, kLowestChoices, 25);
        s.toleranceCents = std::clamp(toleranceCents, kMinToleranceCents, kMaxToleranceCents);
        s.accidentals = pick(accidentals, 0, static_cast<int>(pitch::Accidentals::Flats), 0);
        s.response = pick(response, 0, static_cast<int>(Response::Smooth), static_cast<int>(Response::Normal));
        s.gateDb = std::clamp(gateDb, kMinGateDb, kMaxGateDb);
        s.historySeconds = oneOf(historySeconds, kHistoryChoices, 10);
        s.historySide = pick(historySide, 0, static_cast<int>(HistorySide::Right), 0);
        s.mainReadout = pick(mainReadout, 0, static_cast<int>(MainReadout::Settled), 0);
        s.textSize = oneOf(textSize, kTextSizes, 10);
        s.needleScale = pick(needleScale, 0, static_cast<int>(NeedleScale::Fine), static_cast<int>(NeedleScale::Fine));
        s.historyShows = pick(historyShows, 0, static_cast<int>(HistoryShows::BassLine), 0);
        s.historyScale = pick(historyScale, 0, static_cast<int>(HistoryScale::Fixed75), 0);
        s.historyDetail = pick(historyDetail, 0, static_cast<int>(HistoryDetail::Everything), 0);
        s.appearance = pick(appearance, AppearanceAuto, AppearanceDark, AppearanceAuto);
        s.theme = pick(theme, 0, kThemeCount - 1, 0);
        return s;
    }

    double referenceHz() const { return referenceTenths / 10.0; }
    // The history draws the bass line, and is there to draw it.
    bool showsBassLine() const {
        return historyShows == static_cast<int>(HistoryShows::BassLine) && view != static_cast<int>(View::Needle);
    }
};

// Every field with its state key, for StateWriter / StateReader.
template <class Visitor>
void visitFields(TunerSettings& s, Visitor&& v) {
    v("view", s.view);
    v("reference_tenths_hz", s.referenceTenths);
    v("lowest_hz", s.lowestHz);
    v("tolerance_cents", s.toleranceCents);
    v("accidentals", s.accidentals);
    v("response", s.response);
    v("gate_db", s.gateDb);
    v("history_seconds", s.historySeconds);
    v("show_settled", s.showSettled);
    v("show_hz", s.showHz);
    v("history_side", s.historySide);
    v("main_readout", s.mainReadout);
    v("text_size", s.textSize);
    v("needle_scale", s.needleScale);
    v("history_shows", s.historyShows);
    v("every_note", s.everyNote);
    v("history_range", s.historyScale);
    v("history_detail", s.historyDetail);
    v("appearance", s.appearance);
    v("theme", s.theme);
    static constexpr const char* kColorKeys[kColorCount] = {"background", "text", "in_tune", "off"};
    for (int i = 0; i < kColorCount; ++i) {
        v(std::string("light.") + kColorKeys[i], s.light[i]);
        v(std::string("dark.") + kColorKeys[i], s.dark[i]);
    }
}

// Stamp a theme's colors into `s`. No-op for 0 (Custom) or an invalid index.
inline void applyTheme(TunerSettings& s, int index) {
    if (index <= 0 || index >= kThemeCount) return;
    const TunerTheme& t = tunerThemes()[index];
    std::copy(std::begin(t.light), std::end(t.light), s.light);
    std::copy(std::begin(t.dark), std::end(t.dark), s.dark);
    s.theme = index;
}

// The theme whose colors all match `s`, or 0 (Custom) if none does. The
// stored index wins when it matches: Custom and Classic (Green) share colors.
inline int themeMatching(const TunerSettings& s) {
    const auto matches = [&s](int i) {
        const TunerTheme& t = tunerThemes()[i];
        return std::equal(std::begin(s.light), std::end(s.light), t.light) &&
               std::equal(std::begin(s.dark), std::end(s.dark), t.dark);
    };
    if (s.theme > 0 && s.theme < kThemeCount && matches(s.theme)) return s.theme;
    for (int i = 1; i < kThemeCount; ++i) {
        if (matches(i)) return i;
    }
    return 0;
}

// Colours saved before 0.2.5, when in tune was always the level colour: a
// theme they match exactly is stamped anew (P3 amber's and Sunset's in tune
// changed). Anything else, custom colours included, stays.
inline void migrateThemeColours(TunerSettings& s) {
    for (int i = 1; i < kThemeCount; ++i) {
        const meter::MeterTheme& m = meter::kMeterThemes[i];
        const uint32_t oldLight[kColorCount] = {m.light[0], m.light[1], m.light[2], m.light[3]};
        const uint32_t oldDark[kColorCount] = {m.dark[0], m.dark[1], m.dark[2], m.dark[3]};
        if (std::equal(std::begin(s.light), std::end(s.light), oldLight) &&
            std::equal(std::begin(s.dark), std::end(s.dark), oldDark)) {
            applyTheme(s, i);
            return;
        }
    }
}

// The engine's settings. The history keeps the longest span the view offers,
// so a longer choice shows what was already there.
inline EngineSettings engineSettings(const TunerSettings& settings) {
    const TunerSettings t = settings.sanitized();
    EngineSettings e;
    e.referenceHz = t.referenceHz();
    e.minHz = t.lowestHz;
    e.maxHz = kHighestHz;
    e.gateDb = t.gateDb;
    e.responseSeconds = kResponseSeconds[t.response];
    e.historySeconds = *std::max_element(std::begin(kHistoryChoices), std::end(kHistoryChoices));
    e.bassLine = t.showsBassLine();
    return e;
}

} // namespace kathos::tuner
