//
//  TunerScale.h
//  kathos-core
//
//  The needle's geometry and the history's range, apart from drawing so
//  they can be tested: where a reading sits on the arc (a linear or a fine
//  scale, and the sticky zone past +-50 cents), which neighbouring note a
//  reading is nearer to, and when the history widens to +-75. Pure C++.
//

#pragma once

#include "kathos/tuner/TunerEngine.h"

#include <algorithm>
#include <cmath>

namespace kathos::tuner {

// How cents map to the needle's angle within +-50.
enum class NeedleScale : int {
    Linear = 0,   // even
    Fine = 1,     // stretched near 0: +-10 cents take about 40 % of each half
};

// The main scale: +-50 cents over +-kArcDegrees from straight up.
constexpr double kScaleCents = 50.0;
constexpr double kArcDegrees = 55.0;
// Fine: angle = kArcDegrees * (|c| / 50) ^ kFineExponent.
constexpr double kFineExponent = 0.55;
// A held note keeps its name up to this far off (the engine's hysteresis):
// the arc extends to it, dotted, on the side a reading is on.
constexpr double kStickyCents = kScaleCents + TunerEngine::kHysteresis * 100.0;
// The sticky zone takes this share of the main scale's angle per cent (in
// both scales), so its room can be reserved without shrinking the arc much.
constexpr double kStickyCompression = 0.5;

// The needle's angle in degrees from straight up for `cents` (clamped to
// the sticky zone's end).
inline double needleDegrees(double cents, NeedleScale scale) {
    const double c = std::clamp(cents, -kStickyCents, kStickyCents);
    const double a = std::fabs(c);
    const double sign = c < 0.0 ? -1.0 : 1.0;
    if (a <= kScaleCents) {
        const double share = a / kScaleCents;
        return sign * kArcDegrees * (scale == NeedleScale::Fine ? std::pow(share, kFineExponent) : share);
    }
    const double perCent = kArcDegrees / kScaleCents * kStickyCompression;
    return sign * (kArcDegrees + (a - kScaleCents) * perCent);
}

// The furthest the needle goes, for reserving room beside the arc.
inline double maxNeedleDegrees() { return needleDegrees(kStickyCents, NeedleScale::Linear); }

// The neighbour a reading is nearer to than to its own (sticky) note: lit
// beside the big note when the reading is past +-50 cents.
struct Neighbour {
    bool lit = false;
    int note = 0;         // MIDI number
    double cents = 0.0;   // from that neighbour
};

inline Neighbour nearerNeighbour(int note, double cents) {
    Neighbour n;
    if (cents > kScaleCents) n = {true, note + 1, cents - 100.0};
    else if (cents < -kScaleCents) n = {true, note - 1, cents + 100.0};
    return n;
}

// The history's range: +-50, widened to kExtendedRangeCents while a
// settled value lies beyond +-50, and for kExtensionHoldSeconds after the
// last one, so it does not flip back and forth.
constexpr double kExtendedRangeCents = 75.0;
constexpr double kExtensionHoldSeconds = 2.0;

class HistoryRange {
public:
    // `needed`: a settled value in the window lies beyond +-50; `now` on the
    // engine's clock. Returns true when the range changed.
    bool update(bool needed, double now) {
        if (needed) _lastNeeded = now;
        const bool extended = needed || (_extended && now - _lastNeeded < kExtensionHoldSeconds);
        const bool changed = extended != _extended;
        _extended = extended;
        return changed;
    }
    bool extended() const { return _extended; }
    double cents() const { return _extended ? kExtendedRangeCents : kScaleCents; }

private:
    bool _extended = false;
    double _lastNeeded = -1e9;
};

// The history's range as set: Auto widens and narrows (HistoryRange), the
// others stay put.
enum class HistoryScale : int {
    Auto = 0,
    Fixed50 = 1,   // +-50: a note settled beyond sits on the edge
    Fixed75 = 2,   // +-75 always, the room past +-50 tinted
};

inline double historyRangeCents(HistoryScale scale, const HistoryRange& range) {
    switch (scale) {
    case HistoryScale::Fixed50: return kScaleCents;
    case HistoryScale::Fixed75: return kExtendedRangeCents;
    case HistoryScale::Auto: break;
    }
    return range.cents();
}

// How much of the pitch the history draws. Clean keeps held notes and the
// glides into and out of them; the looser levels also show short notes and
// stray glides, so on a dense mix (several notes at once, fast sequences)
// more of what is found shows, and more of it is wrong. Readings the engine
// finds unclear are never drawn (TunerEngine::kConfidentClarity).
enum class HistoryDetail : int {
    Clean = 0,
    More = 1,
    Everything = 2,
};

struct HistoryRules {
    // A stretch of pitch shorter than this many readings (10 ms each) is not
    // drawn; steep parts (glides, attacks) only in a stretch that holds the
    // note this long, unless freeGlides.
    int minRun = 5;
    // A note gets drawn, and labelled, once it has this many clear readings.
    int minConfident = TunerEngine::kConfidentReadings;
    bool freeGlides = false;
    // A glide spanning more than this many cents is left out.
    double maxGlideCents = 60.0;
};

inline HistoryRules historyRules(HistoryDetail detail) {
    switch (detail) {
    case HistoryDetail::More: return {3, 4, false, 60.0};
    case HistoryDetail::Everything: return {1, 1, true, 1e9};
    case HistoryDetail::Clean: break;
    }
    return {};
}

} // namespace kathos::tuner
