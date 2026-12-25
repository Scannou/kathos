//
//  Decimator.h
//  kathos-core
//
//  The mid (L+R)/2 of a stereo stream at a fraction of its sample rate, for
//  an analysis that only looks at low frequencies: the same stretch of audio
//  then takes a shorter FFT.
//
//  A Kaiser-windowed sinc cut off at the new Nyquist frequency. With new
//  rates of 44.1 kHz and up, everything below 10 kHz passes within 0.001 dB,
//  and what would fold onto it is at least 90 dB down (95 below 5 kHz).
//  Between 10 kHz and the new Nyquist frequency neither holds.
//

#pragma once

#include <algorithm>
#include <cstddef>
#include <vector>

namespace kathos::spectrum {

class Decimator {
public:
    // Allocates. Keeps one of every `factor` (2 or more) samples. Clears the
    // history.
    void configure(size_t factor);

    // Forget the history: the next frames start from silence.
    void reset();

    // Interleaved stereo frames of any count. Calls onFrames(lr, frames) with
    // the mid at the lower rate in both channels, for Stft. No allocation.
    template <class OnFrames>
    void feed(const float* lr, size_t frames, OnFrames&& onFrames) {
        while (frames > 0) {
            const size_t take = std::min(frames, kBlock);
            const size_t made = process(lr, take);
            if (made > 0) onFrames(static_cast<const float*>(_out.data()), made);
            lr += 2 * take;
            frames -= take;
        }
    }

private:
    static constexpr size_t kBlock = 1024;   // most input frames filtered at once

    size_t process(const float* lr, size_t frames);

    size_t _factor = 2;
    size_t _untilNext = 0;          // input frames before the next one kept
    std::vector<float> _taps;
    std::vector<float> _history;    // the last _taps.size() - 1 mids, then room for a block
    std::vector<float> _out;        // interleaved stereo
};

} // namespace kathos::spectrum
