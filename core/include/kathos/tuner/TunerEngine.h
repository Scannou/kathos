//
//  TunerEngine.h
//  kathos-core
//
//  Kathos Tuner's analysis: the pitch of the latest audio every 10 ms
//  (PitchDetector), which note it is, and how the note sits: the needle's
//  smoothed cents, and where the note settles once its attack is over (a
//  plucked string starts sharp and falls back; the settled value is the one
//  to tune to). Keeps the readings of the last seconds for the history.
//
//  Note changes need a few readings in a row, so one stray estimate (an
//  octave jump in an attack) does not flip the note.
//
//  A bass note (below 100 Hz) is measured again on the input low-passed at
//  150 Hz. The detector is made for one instrument; in a whole mix the
//  notes above pull its reading of the bass (a partial whose period nearly
//  divides the bass's shifts the peak it picks), by up to a semitone. A
//  solo instrument reads the same either way.
//
//  Pure C++; one thread at a time. configure() allocates.
//

#pragma once

#include "kathos/pitch/PitchDetector.h"

#include <cstddef>
#include <cstdint>
#include <deque>
#include <vector>

namespace kathos::tuner {

struct EngineSettings {
    double referenceHz = 440.0;   // A4
    double minHz = 40.0;          // lowest pitch looked for
    double maxHz = 4400.0;
    double gateDb = -55.0;        // quieter windows have no pitch
    double responseSeconds = 0.08;   // the needle's smoothing time constant
    double historySeconds = 30.0;    // readings kept
};

// One analysis, every kHopSeconds.
struct Reading {
    double time = 0.0;     // seconds on the engine's clock
    float hz = 0.0f;       // 0: no pitch
    float cents = 0.0f;    // from `note`
    int note = 0;          // MIDI number of the note it counts towards
    uint32_t segment = 0;  // the note segment it belongs to; 0 = none

    bool voiced() const { return hz > 0.0f; }
};

// One note from its start until it stops or another takes over.
struct Segment {
    uint32_t id = 0;
    int note = 0;
    double start = 0.0;
    double end = 0.0;          // last voiced reading so far
    bool hasSettled = false;   // enough of the note after its attack
    float settledCents = 0.0f;
};

struct Snapshot {
    bool hasNote = false;   // a note was found since the last reset
    bool active = false;    // and it is still sounding
    int note = 0;
    double hz = 0.0;        // latest voiced estimate
    double cents = 0.0;     // smoothed, from `note`
    bool hasSettled = false;
    double settledCents = 0.0;
    double levelDb = -120.0;   // the latest window, dBFS
    double time = 0.0;
};

class TunerEngine {
public:
    static constexpr double kHopSeconds = 0.01;
    // A note's first stretch, left out of its settled value.
    static constexpr double kAttackSeconds = 0.15;
    // The settled value is the median of this much of the note's latest
    // readings (after the attack), so it follows a peg being turned.
    static constexpr double kSettleSeconds = 0.5;
    // A note stops after this long without pitch.
    static constexpr double kReleaseSeconds = 0.2;
    // How far past the half-way point to the next note a pitch may go
    // before it can count as that note (semitones).
    static constexpr double kHysteresis = 0.2;
    // Readings in a row a new note needs, during a note and from silence.
    static constexpr int kConfirmReadings = 3;
    static constexpr int kConfirmFromSilence = 2;
    // Notes below this are measured again on the low-passed input ...
    static constexpr double kRefineBelowHz = 100.0;
    static constexpr double kLowPassHz = 150.0;
    // ... and that reading kept when within this of the first (cents), or,
    // when the whole input gave none, when it is this clear.
    static constexpr double kRefineCents = 150.0;
    static constexpr double kRefineClarity = 0.9;

    // Allocates; forgets everything. Unconfigured (or `sampleRate` 0) it
    // only lets time pass.
    void configure(const EngineSettings& settings, double sampleRate);
    // Settings that need no new window (reference, gate, response, history):
    // applied without forgetting anything.
    void update(const EngineSettings& settings);
    const EngineSettings& settings() const { return _settings; }
    double sampleRate() const { return _sampleRate; }

    void reset();

    // Interleaved frames with `channels` (1 or 2) channels; stereo is mixed
    // to mono.
    void process(const float* frames, size_t count, int channels);
    // Time passes without audio (a stopped host).
    void idle(double seconds);

    double time() const { return _time; }
    Snapshot snapshot() const;
    // Oldest first, the last historySeconds.
    const std::deque<Reading>& history() const { return _history; }
    const std::deque<Segment>& segments() const { return _segments; }

private:
    void analyse();
    void take(const pitch::PitchEstimate& estimate, double time);
    void accept(double hz, double note, double time);
    void startSegment(int note, double time);
    void endSegment();
    void releaseIfQuiet();
    void settle(Segment& segment);
    void trim();

    EngineSettings _settings;
    double _sampleRate = 0.0;
    pitch::PitchDetector _detector;
    size_t _hop = 0;

    std::vector<float> _ring;   // the latest window of mono audio
    size_t _ringPos = 0;
    size_t _filled = 0;
    size_t _sinceHop = 0;
    std::vector<float> _window;
    // The input low-passed (4th-order Butterworth, two biquads), kept in a
    // ring like the input.
    struct Biquad {
        double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, s1 = 0, s2 = 0;
        float run(float x) {
            const double y = b0 * x + s1;
            s1 = b1 * x - a1 * y + s2;
            s2 = b2 * x - a2 * y;
            return static_cast<float>(y);
        }
    };
    Biquad _lowPass[2];
    std::vector<float> _lowRing;
    std::vector<float> _lowWindow;

    double _time = 0.0;
    std::deque<Reading> _history;
    std::deque<Segment> _segments;
    uint32_t _nextSegment = 1;

    bool _tracking = false;
    int _note = 0;
    double _lastVoiced = 0.0;
    double _lastHz = 0.0;
    double _smoothed = 0.0;
    int _pendingNote = 0;
    int _pendingCount = 0;
    bool _hasNote = false;
    double _levelDb = -120.0;
    std::vector<float> _scratch;   // settled-value median
};

} // namespace kathos::tuner
