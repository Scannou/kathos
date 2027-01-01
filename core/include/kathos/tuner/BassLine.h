//
//  BassLine.h
//  kathos-core
//
//  The strongest line of a mix's bass over time, slides and short notes too.
//  The tuner proper (TunerEngine) looks for the one period of the whole
//  input, which a mix has not got while a kick and a sliding bass sound at
//  once. Here the peaks of a spectrum are followed instead: on the line as
//  long as it is near the loudest one, over to another when that is clearly
//  louder.
//
//  It follows what is loudest, not what a note is called: a bass whose
//  second harmonic is its strongest reads an octave high. Right for seeing
//  what the bass does, not for tuning. Pure C++, no SDK.
//

#pragma once

#include "kathos/spectrum/Fft.h"

#include <cstddef>
#include <cstdint>
#include <deque>
#include <memory>
#include <vector>

namespace kathos::tuner {

// One analysis, every TunerEngine hop.
struct BassReading {
    double time = 0.0;      // seconds on the engine's clock: the middle of what was analysed
    float hz = 0.0f;        // 0: nothing loud enough
    float levelDb = 0.0f;   // of this line alone, dBFS RMS
    float strength = 0.0f;  // 1: the loudest lately, 0: barely heard beside it
    uint32_t line = 0;      // changes where the line breaks; 0 = none

    bool voiced() const { return hz > 0.0f; }
};

class BassLine {
public:
    // Where lines are looked for: G#0 up to G3.
    static constexpr double kMinHz = 25.0;
    static constexpr double kMaxHz = 200.0;
    // What one analysis hears. Shorter follows slides better, longer tells
    // notes apart and holds a low one steadier.
    static constexpr double kWindowSeconds = 0.12;
    static constexpr double kHopSeconds = 0.01;
    // The line is left for a louder one this many dB above it ...
    static constexpr double kSwitchDb = 9.0;
    // ... and goes on with a peak within this many cents of where it heads,
    // which is at most as fast a slide as this (an octave in a quarter of a
    // second moves 48 a hop).
    static constexpr double kReachCents = 50.0;
    static constexpr double kMaxSlopeCents = 50.0;
    // Quieter than the loudest line by more than this is not the bass but what
    // drums and reverb leave there. The loudest is forgotten at so many dB a
    // second, so that a quiet passage shows its own bass soon.
    static constexpr double kBelowLoudestDb = 14.0;
    static constexpr double kForgetDbPerSecond = 6.0;
    // Above this what sounds is more and more often another instrument: for the
    // choice it counts as this much quieter for every octave.
    static constexpr double kLeanAboveHz = 100.0;
    static constexpr double kLeanDbPerOctave = 6.0;

    // Allocates; forgets everything. Lines quieter than `gateDb` (dBFS RMS)
    // are not heard, readings are kept for `historySeconds`.
    void configure(double sampleRate, double gateDb, double historySeconds);
    void setGate(double gateDb) { _gateDb = gateDb; }
    void reset();

    // One sample of clean mono audio, the last of it at `time`.
    void push(float sample, double time) {
        float v = _lowPass[1].run(_lowPass[0].run(sample));
        if (++_sinceKept < _keepEvery) return;
        _sinceKept = 0;
        keep(v, time);
    }
    // Forget what is older than the history at `now`.
    void trim(double now);

    // Oldest first.
    const std::deque<BassReading>& history() const { return _history; }

private:
    struct Biquad {
        double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, s1 = 0, s2 = 0;
        float run(float x) {
            const double y = b0 * x + s1;
            s1 = b1 * x - a1 * y + s2;
            s2 = b2 * x - a2 * y;
            return static_cast<float>(y);
        }
    };
    struct Peak {
        double hz = 0.0;
        double db = 0.0;
        double weight = 0.0;   // db, less what kLeanDbPerOctave takes
    };

    void keep(float sample, double time);
    void analyse(double time);
    void findPeaks();
    // The peak the line goes on with, or the loudest; null without any.
    const Peak* follow() const;

    double _gateDb = -48.0;
    double _historySeconds = 30.0;

    // The input low-passed, one of every `_keepEvery` samples of it.
    Biquad _lowPass[2];
    size_t _keepEvery = 1;
    size_t _sinceKept = 0;
    double _rate = 0.0;            // of what is kept
    std::vector<float> _ring;      // the latest window of it
    size_t _ringPos = 0;
    size_t _filled = 0;
    double _untilHop = 0.0;        // kept samples before the next analysis

    std::unique_ptr<spectrum::RealFft> _fft;
    std::vector<float> _window;    // Hann
    double _toRms = 0.0;           // a bin's magnitude to the RMS of a sine there
    std::vector<float> _frame;     // windowed, zero padded to the FFT's size
    std::vector<float> _re, _im;
    std::vector<double> _db;       // the bins looked at, with one more at either end
    size_t _firstBin = 0;
    std::vector<Peak> _peaks;

    double _hz = 0.0;              // the line now; 0 = none
    double _slope = 0.0;           // cents a hop, smoothed
    double _loudestDb = -200.0;    // lately
    uint32_t _line = 0;
    std::deque<BassReading> _history;
};

} // namespace kathos::tuner
