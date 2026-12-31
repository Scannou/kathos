//
//  CompassSettings.h
//  kathos-core
//
//  Every user setting of Kathos Compass as one plain value, its ranges, the
//  colour themes, the wheel's geometry and the mapping to the engine's
//  settings. Nothing here touches any platform API.
//

#pragma once

#include "kathos/compass/CompassEngine.h"
#include "kathos/core/Appearance.h"
#include "kathos/meter/MeterThemes.h"
#include "kathos/pitch/Notes.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <iterator>
#include <string>

namespace kathos::compass {

enum class Order : int {
    Chromatic = 0,       // C, C#, D ... a semitone per step
    CircleOfFifths = 1,  // C, G, D ... a fifth per step: chords and keys make compact shapes
};

// How strictly peaks must look like held notes, for busy mixes.
enum class Focus : int {
    Off = 0,      // every peak counts
    Normal = 1,   // 8 dB above the spectrum round it, held 60 ms, sharp as a tone (4 dB)
    Strong = 2,   // 14 dB, held 100 ms, sharper (5 dB)
};
constexpr double kFocusProminenceDb[] = {0.0, 8.0, 14.0};
constexpr int kFocusStableFrames[] = {1, 3, 5};
constexpr double kFocusSharpnessDb[] = {0.0, 4.0, 5.0};

// What the middle of the wheel shows.
enum class Centre : int {
    Chord = 0,         // the chord's name; the loudest note when there is none
    LoudestNote = 1,   // the loudest note and its cents
    Nothing = 2,
};

enum class Resolution : int {
    Fast = 0,     // 0.17 s of audio at 48 kHz: quick, but low notes a semitone apart blur
    Fine = 1,     // 0.34 s
    Finest = 2,   // 0.68 s: separates bass notes, slow to follow
};
// At least this much; the FFT takes the next power of two.
constexpr double kResolutionSeconds[] = {0.12, 0.25, 0.5};

// --- Ranges ---
constexpr int kMinReferenceTenths = 4000;
constexpr int kMaxReferenceTenths = 4800;
constexpr int kDefaultReferenceTenths = 4400;
// dB from the loudest note (the rim) to the hub's edge. A spoke's length is
// its level within this range, so a wider range draws quieter notes longer
// (a note 20 dB down: 17 % of the way at 24, 44 % at 36, 67 % at 60) and
// shows more faint ones; a tighter one keeps only the strongest.
constexpr int kRangeChoices[] = {18, 24, 36, 60};
constexpr int kDefaultRangeDb = 36;
constexpr int kTextSizes[] = {9, 10, 12, 14};   // note names and the middle's text, pt at Medium (10); as Kathos Vectorscope
constexpr int kMinReleaseMs = 50;
constexpr int kMaxReleaseMs = 3000;
constexpr int kMinGateDb = -90;
constexpr int kMaxGateDb = -30;
// Lean: the cents that tilt a spoke half a slot (15 degrees); 0 = no lean.
constexpr int kLeanChoices[] = {0, 50, 20};

// The four colours of one appearance.
enum ColorIndex {
    ColorBackground = 0,
    ColorText = 1,      // note names, rings
    ColorNotes = 2,     // the spokes
    ColorLoudest = 3,   // the loudest note's spoke and name
    kColorCount = 4,
};
constexpr const char* kColorNames[kColorCount] = {"Background", "Text", "Notes", "Loudest note"};

// --- Themes ---
//
// The same names and order as the other plugins' themes: Kathos Meter's
// background, text, level and warning colours.

struct CompassTheme {
    const char* name;
    uint32_t light[kColorCount];
    uint32_t dark[kColorCount];
};

constexpr int kThemeCount = meter::kMeterThemeCount;

inline const std::array<CompassTheme, kThemeCount>& compassThemes() {
    static const std::array<CompassTheme, kThemeCount> themes = [] {
        std::array<CompassTheme, kThemeCount> t{};
        for (int i = 0; i < kThemeCount; ++i) {
            const meter::MeterTheme& m = meter::kMeterThemes[i];
            t[i] = {m.name, {m.light[0], m.light[1], m.light[2], m.light[3]}, {m.dark[0], m.dark[1], m.dark[2], m.dark[3]}};
        }
        return t;
    }();
    return themes;
}

constexpr int kDefaultTheme = 12;   // P3 amber

struct CompassSettings {
    int order = static_cast<int>(Order::Chromatic);
    int accidentals = static_cast<int>(pitch::Accidentals::Sharps);
    int referenceTenths = kDefaultReferenceTenths;   // A4, tenths of a Hz
    int resolution = static_cast<int>(Resolution::Fine);
    bool foldHarmonics = true;
    int rangeDb = kDefaultRangeDb;   // one of kRangeChoices
    int releaseMs = 300;
    int gateDb = -42;
    int leanCents = 20;        // one of kLeanChoices
    bool outline = true;       // a shape through the spoke tips
    int centre = static_cast<int>(Centre::Chord);
    int focus = static_cast<int>(Focus::Normal);
    int textSize = 10;   // one of kTextSizes

    // Appearance
    int appearance = AppearanceAuto;
    int theme = kDefaultTheme;   // index into compassThemes(); 0 = custom colors
    uint32_t light[kColorCount] = {0xFFF7F3EA, 0xFF4D4030, 0xFFB86A00, 0xFF8A5A00};
    uint32_t dark[kColorCount] = {0xFF130F07, 0xFFE8D4AE, 0xFFFFB000, 0xFFFFD27A};

    CompassSettings sanitized() const {
        CompassSettings s = *this;
        const auto pick = [](int v, int lo, int hi, int fallback) { return v < lo || v > hi ? fallback : v; };
        const auto oneOf = [](int v, const auto& choices, int fallback) {
            return std::find(std::begin(choices), std::end(choices), v) != std::end(choices) ? v : fallback;
        };
        s.order = pick(order, 0, static_cast<int>(Order::CircleOfFifths), 0);
        s.accidentals = pick(accidentals, 0, static_cast<int>(pitch::Accidentals::Flats), 0);
        s.referenceTenths = std::clamp(referenceTenths, kMinReferenceTenths, kMaxReferenceTenths);
        s.resolution = pick(resolution, 0, static_cast<int>(Resolution::Finest), static_cast<int>(Resolution::Fine));
        // The nearest choice (ranges saved before 0.2.5 were 20, 30, 40 or 60),
        // the higher on a tie, so the old default 30 becomes the new default.
        const int range = std::clamp(rangeDb, *std::begin(kRangeChoices), *std::prev(std::end(kRangeChoices)));
        s.rangeDb = kRangeChoices[0];
        for (int c : kRangeChoices) {
            if (std::abs(c - range) <= std::abs(s.rangeDb - range)) s.rangeDb = c;
        }
        s.releaseMs = std::clamp(releaseMs, kMinReleaseMs, kMaxReleaseMs);
        s.gateDb = std::clamp(gateDb, kMinGateDb, kMaxGateDb);
        s.leanCents = oneOf(leanCents, kLeanChoices, 20);
        s.centre = pick(centre, 0, static_cast<int>(Centre::Nothing), 0);
        s.focus = pick(focus, 0, static_cast<int>(Focus::Strong), static_cast<int>(Focus::Normal));
        s.textSize = std::find(std::begin(kTextSizes), std::end(kTextSizes), textSize) != std::end(kTextSizes) ? textSize : 10;
        s.appearance = pick(appearance, AppearanceAuto, AppearanceDark, AppearanceAuto);
        s.theme = pick(theme, 0, kThemeCount - 1, 0);
        return s;
    }

    double referenceHz() const { return referenceTenths / 10.0; }
};

template <class Visitor>
void visitFields(CompassSettings& s, Visitor&& v) {
    v("order", s.order);
    v("accidentals", s.accidentals);
    v("reference_tenths_hz", s.referenceTenths);
    v("resolution", s.resolution);
    v("fold_harmonics", s.foldHarmonics);
    v("range_db", s.rangeDb);
    v("release_ms", s.releaseMs);
    v("gate_db", s.gateDb);
    v("lean_cents", s.leanCents);
    v("outline", s.outline);
    v("centre", s.centre);
    v("focus", s.focus);
    v("text_size", s.textSize);
    v("appearance", s.appearance);
    v("theme", s.theme);
    static constexpr const char* kColorKeys[kColorCount] = {"background", "text", "notes", "loudest"};
    for (int i = 0; i < kColorCount; ++i) {
        v(std::string("light.") + kColorKeys[i], s.light[i]);
        v(std::string("dark.") + kColorKeys[i], s.dark[i]);
    }
}

inline void applyTheme(CompassSettings& s, int index) {
    if (index <= 0 || index >= kThemeCount) return;
    const CompassTheme& t = compassThemes()[index];
    std::copy(std::begin(t.light), std::end(t.light), s.light);
    std::copy(std::begin(t.dark), std::end(t.dark), s.dark);
    s.theme = index;
}

inline int themeMatching(const CompassSettings& s) {
    const auto matches = [&s](int i) {
        const CompassTheme& t = compassThemes()[i];
        return std::equal(std::begin(s.light), std::end(s.light), t.light) &&
               std::equal(std::begin(s.dark), std::end(s.dark), t.dark);
    };
    if (s.theme > 0 && s.theme < kThemeCount && matches(s.theme)) return s.theme;
    for (int i = 1; i < kThemeCount; ++i) {
        if (matches(i)) return i;
    }
    return 0;
}

inline EngineSettings engineSettings(const CompassSettings& settings) {
    const CompassSettings c = settings.sanitized();
    EngineSettings e;
    e.referenceHz = c.referenceHz();
    e.windowSeconds = kResolutionSeconds[c.resolution];
    e.gateDb = c.gateDb;
    e.foldHarmonics = c.foldHarmonics;
    e.prominenceDb = kFocusProminenceDb[c.focus];
    e.stableFrames = kFocusStableFrames[c.focus];
    e.sharpnessDb = kFocusSharpnessDb[c.focus];
    e.releaseSeconds = c.releaseMs / 1000.0;
    return e;
}

// --- The wheel ---

// Where pitch class `pc` sits on the wheel, 0 .. 11 clockwise from the top.
inline int slotOf(int pc, Order order) {
    pc = pitch::pitchClass(pc);
    return order == Order::CircleOfFifths ? (pc * 7) % 12 : pc;
}

// The spoke's angle in degrees clockwise from straight up: the slot's
// centre, tilted by the cents (half a slot, 15 degrees, at `leanCents`).
inline double spokeAngle(int pc, double cents, Order order, int leanCents) {
    const double centre = slotOf(pc, order) * 30.0;
    if (leanCents <= 0) return centre;
    return centre + std::clamp(cents / leanCents, -1.0, 1.0) * 15.0;
}

// A note's spoke length, 0 .. 1: its level within `rangeDb` of the loudest,
// nothing for notes below the gate.
inline double spokeLength(double power, double top, int rangeDb, double gateDb) {
    if (!(power > 0.0) || !(top > 0.0)) return 0.0;
    const double db = 10.0 * std::log10(power);
    const double topDb = 10.0 * std::log10(top);
    const double floor = std::max(topDb - rangeDb, gateDb);
    if (topDb <= floor) return 0.0;
    return std::clamp((db - floor) / (topDb - floor), 0.0, 1.0);
}

} // namespace kathos::compass
