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
#include <tuple>
#include <utility>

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

// A value that glides to where it should be, as the other analyzers' scales do
// (AutoTop), rather than jump there. An editor just opened does not start with
// a glide.
class Glide {
public:
    static constexpr double kSeconds = 0.1;   // time constant
    explicit Glide(double value) : _value(value) {}
    double value() const { return _value; }
    // `now` on the engine's clock. `within`: as good as there. Returns true when
    // the value changed.
    bool toward(double target, double now, double within) {
        if (_from < 0.0 || now < _from) _from = _last = now;
        const double elapsed = now - _last;
        _last = now;
        const double before = _value;
        _value += (target - _value) * (now - _from < kSeconds ? 1.0 : 1.0 - std::exp(-elapsed / kSeconds));
        if (std::fabs(target - _value) < within) _value = target;
        return _value != before;
    }

private:
    double _value;
    double _from = -1.0, _last = 0.0;
};

class HistoryRange {
public:
    // `needed`: a settled value in the window lies beyond +-50; `now` on the
    // engine's clock. Returns true when the range changed.
    bool update(bool needed, double now) {
        if (needed) _lastNeeded = now;
        _extended = needed || (_extended && now - _lastNeeded < kExtensionHoldSeconds);
        return _cents.toward(_extended ? kExtendedRangeCents : kScaleCents, now, 0.1);
    }
    bool extended() const { return _extended; }
    // As shown, on the way to +-50 or +-75 for a moment.
    double cents() const { return _cents.value(); }

private:
    bool _extended = false;
    double _lastNeeded = -1e9;
    Glide _cents{kScaleCents};
};

// The bass line's history: the notes it can hold up its side, as MIDI numbers,
// G#0 to G3, and the fewest it shows.
constexpr int kBassLowestNote = 20;
constexpr int kBassHighestNote = 55;
constexpr int kBassFewestNotes = 13;
// A line shorter than this is a stray (a drum's knock) and not drawn.
constexpr double kBassMinLineSeconds = 0.08;

// Which notes the bass line's history shows: those on screen and one more at
// either end. Wider at once when a line needs it; narrower only when that has
// been enough for a while and saves a few rows.
class NoteRange {
public:
    static constexpr double kHoldSeconds = 2.0;
    static constexpr int kLeastSaved = 3;

    // The lowest and highest note drawn (MIDI numbers and between), low above
    // high for none: then it stays. Returns true when what is shown changed.
    bool update(double lowest, double highest, double now) {
        if (lowest <= highest) {
            if (!_fitted || lowest < _low || highest > _high) {
                // As it has to move, both ends go where they belong, in one.
                _fitted = true;
                std::tie(_low, _high) = fitting(lowest, highest);
                wait(now);
            }
            // What every line since the wait began would have needed.
            _waitLowest = std::min(_waitLowest, lowest);
            _waitHighest = std::max(_waitHighest, highest);
            if (now - _waitFrom >= kHoldSeconds) {
                const auto [lowWas, highWas] = fitting(_waitLowest, _waitHighest);
                if ((_high - _low) - (highWas - lowWas) >= kLeastSaved) {
                    _low = lowWas;
                    _high = highWas;
                }
                wait(now);
            }
        }
        const bool lowMoved = _shownLow.toward(_low, now, 0.02);
        const bool highMoved = _shownHigh.toward(_high, now, 0.02);
        return lowMoved || highMoved;
    }
    // The lowest and highest row as shown, between two notes while it glides.
    double low() const { return _shownLow.value(); }
    double high() const { return _shownHigh.value(); }
    // How many rows there are once it stands still.
    int rows() const { return _high - _low + 1; }

private:
    static std::pair<int, int> fitting(double lowest, double highest) {
        int low = std::max(kBassLowestNote, static_cast<int>(std::floor(lowest)) - 1);
        int high = std::min(kBassHighestNote, static_cast<int>(std::ceil(highest)) + 1);
        while (high - low + 1 < kBassFewestNotes) {
            if (high < kBassHighestNote) ++high;
            if (high - low + 1 < kBassFewestNotes && low > kBassLowestNote) --low;
        }
        return {low, high};
    }
    void wait(double now) {
        _waitFrom = now;
        _waitLowest = kBassHighestNote;
        _waitHighest = kBassLowestNote;
    }

    int _low = kBassLowestNote, _high = kBassHighestNote;
    bool _fitted = false;
    double _waitFrom = 0.0;
    double _waitLowest = kBassHighestNote, _waitHighest = kBassLowestNote;
    Glide _shownLow{kBassLowestNote}, _shownHigh{kBassHighestNote};
};

// What the history draws.
enum class HistoryShows : int {
    Tuning = 0,     // cents from the nearest note
    BassLine = 1,   // the strongest bass line (BassLine.h), notes up the side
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
