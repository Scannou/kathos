//
//  Loudness.h
//  kathos-core (ported from foo_jl_levelmeter_mac)
//
//  Programme loudness after ITU-R BS.1770 / EBU R128: K-weighting,
//  momentary (400 ms) and short-term (3 s) loudness, gated integrated
//  loudness and loudness range (EBU Tech 3342). Pure C++, no SDK.
//
//  Audio is cut into 10 ms sub-blocks. The momentary and short-term windows
//  are sums over the last 40 and 300 of them, so the readings update
//  smoothly. Every 100 ms a 400 ms gating block (75% overlap) feeds the
//  integrated measurement, and a short-term value feeds the range and the
//  fixed 60 s history.
//

#pragma once

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace kathos::meter {

struct Biquad {
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
    double z1 = 0, z2 = 0;

    inline double process(double x) {
        // Transposed direct form II
        const double y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return y;
    }
    void clear() { z1 = z2 = 0; }
};

// The two K-weighting stages (high shelf, then high pass) for a sample rate.
void kWeightingFilters(double sampleRate, Biquad &shelf, Biquad &highPass);

// Histogram of loudness values in 0.01 LU steps, -70..+10 LUFS. Keeps the
// summed energy per bin so gated means stay exact to within one bin.
class LoudnessHistogram {
public:
    static constexpr double kMinLufs = -70.0;
    static constexpr double kMaxLufs = 10.0;
    static constexpr double kStep = 0.01;

    LoudnessHistogram();
    void clear();
    // Adds one value; values at or below the -70 LUFS absolute gate are dropped.
    void add(double energy);
    size_t count() const { return _total; }

    // Gated integrated loudness: absolute gate -70 LUFS, relative gate
    // `relativeGate` LU below the mean of what passes it. -inf when empty.
    double gatedLoudness(double relativeGate) const;

    // Loudness range: the 10th to 95th percentile spread after a -20 LU
    // relative gate. 0 when there is nothing to measure.
    double range() const;

private:
    int binOf(double lufs) const;
    double gatedThreshold(double relativeGate) const;

    std::vector<uint32_t> _count;
    std::vector<double> _energy;
    size_t _total = 0;
};

// Short-term loudness over the last 60 seconds. The ring has one slot per
// 100 ms of processed audio and never grows: copying it into a Snapshot does
// not allocate. The current value is kept separately so the drawing can end
// at the latest short-term reading between two ring samples. A stall or the
// absolute loudness gate freezes that endpoint without erasing the ring.
class LoudnessHistory {
public:
    static constexpr size_t kCapacity = 600;
    static constexpr double kSampleSeconds = 0.1;
    static constexpr double kDurationSeconds = kCapacity * kSampleSeconds;

    void reset() {
        _values.fill(0.0f);
        _position = 0;
        _size = 0;
        _pushed = 0;
        _current = 0.0f;
        _hasCurrent = false;
        _frozen = true;
    }

    // Add one 100 ms sample. Quiet and invalid readings freeze the trace;
    // they are not inserted as artificial zero-valued history.
    void push(double lufs) {
        if (!std::isfinite(lufs) || lufs < LoudnessHistogram::kMinLufs) {
            _frozen = true;
            return;
        }
        _values[_position] = static_cast<float>(lufs);
        _position = (_position + 1) % kCapacity;
        if (_size < kCapacity) ++_size;
        ++_pushed;
        _current = static_cast<float>(lufs);
        _hasCurrent = true;
        _frozen = false;
    }

    // Update the live right-hand endpoint. When frozen, keep the last valid
    // value so a stopped or gated meter does not draw a falling tail.
    void setCurrent(double lufs, bool frozen) {
        if (frozen || !std::isfinite(lufs) || lufs < LoudnessHistogram::kMinLufs) {
            _frozen = true;
            return;
        }
        _current = static_cast<float>(lufs);
        _hasCurrent = true;
        _frozen = false;
    }

    void freeze() { _frozen = true; }

    size_t size() const { return _size; }
    // Samples added since the reset, those no longer kept too: the oldest kept
    // is number pushed() - size(), so a sample can be told from its neighbours
    // while the trace moves on.
    uint64_t pushed() const { return _pushed; }
    bool empty() const { return _size == 0; }
    bool hasCurrent() const { return _hasCurrent; }
    bool frozen() const { return _frozen; }
    float current() const { return _current; }

    // Oldest first. `index` must be smaller than size().
    float at(size_t index) const {
        const size_t first = (_position + kCapacity - _size) % kCapacity;
        return _values[(first + index) % kCapacity];
    }
    float latest() const { return _size ? at(_size - 1) : _current; }

    bool operator==(const LoudnessHistory&) const = default;

private:
    std::array<float, kCapacity> _values{};
    size_t _position = 0;
    size_t _size = 0;
    uint64_t _pushed = 0;
    float _current = 0.0f;
    bool _hasCurrent = false;
    bool _frozen = true;
};

class LoudnessMeter {
public:
    LoudnessMeter();

    // channels: 1 (mono) or 2. Changing either keeps the integrated
    // measurement; only the filters and sub-block size follow.
    void configure(double sampleRate, int channels);

    // Interleaved stereo frames (two floats each). In mono only the left
    // value of each frame is measured.
    void process(const float *lr, size_t frames);

    // Advance the momentary and short-term windows through `seconds` of
    // silence (playback paused) without feeding the integrated measurement.
    void pushSilence(double seconds);

    // Audio was lost between the frames before and the ones to come: they do
    // not belong together, so no gating block or range value runs across. The
    // integrated measurement goes on with what follows.
    void gap();

    // Start a new measurement: integrated, range and both windows.
    void reset();

    // LUFS, or -inf when there is not yet anything to report.
    double momentary() const;
    double shortTerm() const;
    double integrated() const;
    // LU; 0 until there are short-term values to compare.
    double range() const;
    // Seconds of audio in the integrated measurement.
    double measuredSeconds() const;
    // Fixed-storage short-term history, oldest sample first through at().
    LoudnessHistory& history() { return _history; }
    const LoudnessHistory& history() const { return _history; }

private:
    void closeSubBlock();
    double windowEnergy(int subBlocks) const;

    static constexpr int kSubBlocksMomentary = 40;   // 400 ms
    static constexpr int kSubBlocksShortTerm = 300;  // 3 s
    static constexpr int kSubBlocksPerStep = 10;     // 100 ms

    double _sampleRate = 0;
    int _channels = 2;
    Biquad _shelf[2], _highPass[2];

    // Current sub-block
    size_t _subBlockLength = 480;
    size_t _subBlockFill = 0;
    double _subBlockSum = 0;

    // Ring of the last 300 sub-blocks: summed weighted square, sample count.
    double _ringSum[kSubBlocksShortTerm];
    uint32_t _ringLen[kSubBlocksShortTerm];
    int _ringPos = 0;
    int _ringFilled = 0;

    // Sub-blocks of real audio since the last gap (pause or reset). Gating
    // blocks and range values are only taken from unbroken audio.
    int _contiguous = 0;
    int _sinceStep = 0;

    // History is paced by real audio frames, including a partial sub-block
    // later dropped by gap() or pushSilence(). Silence adds no frames.
    size_t _historySlotLength = 4800;
    size_t _historyFrameFill = 0;
    size_t _historyDue = 0;
    LoudnessHistory _history;

    // Fractional sub-blocks of silence left over from pushSilence().
    double _silenceCarry = 0;

    LoudnessHistogram _gating;
    LoudnessHistogram _shortTermValues;
    double _integrated;
    double _range = 0;
    double _measuredSeconds = 0.0;   // not samples: the rate may change
};

} // namespace kathos::meter
