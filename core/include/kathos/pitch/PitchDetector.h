//
//  PitchDetector.h
//  kathos-core
//
//  The pitch of one note: McLeod's pitch method (MPM). The normalized
//  square difference function of a window of audio peaks at lags of whole
//  periods; the first of its peaks that comes close to the highest one is
//  the period, refined between samples by a parabola. Picking the first
//  near-highest peak rather than the highest keeps a strong second harmonic
//  from reading an octave low, and a missing fundamental from reading an
//  octave high.
//
//  The autocorrelation runs through the FFT, so a window long enough for
//  a low B string costs a few dozen microseconds.
//
//  Pure C++; not realtime safe to configure (allocates), safe to analyze.
//

#pragma once

#include "kathos/spectrum/Fft.h"

#include <cstddef>
#include <memory>
#include <vector>

namespace kathos::pitch {

struct PitchEstimate {
    double hz = 0.0;        // 0: no pitch found
    double clarity = 0.0;   // 0 .. 1: how periodic the window is (1 = exactly)
    double rms = 0.0;       // linear level of the window

    bool voiced() const { return hz > 0.0; }
};

class PitchDetector {
public:
    // Lowest and highest pitch looked for. The window holds a little over
    // two periods of the lowest: lower limits answer more slowly.
    void configure(double sampleRate, double minHz, double maxHz);

    double sampleRate() const { return _sampleRate; }
    double minHz() const { return _minHz; }
    double maxHz() const { return _maxHz; }
    // Samples analyze() reads.
    size_t windowSize() const { return _window; }

    // A peak counts as the period once it reaches this share of the highest
    // peak (MPM's k).
    static constexpr double kPeakThreshold = 0.9;
    // Windows less periodic than this have no pitch.
    static constexpr double kMinClarity = 0.75;

    // The pitch of windowSize() mono samples, oldest first. Unvoiced when
    // the detector is not configured or nothing periodic enough is found.
    PitchEstimate analyze(const float* samples);

private:
    double _sampleRate = 0.0;
    double _minHz = 0.0;
    double _maxHz = 0.0;
    size_t _window = 0;
    size_t _minLag = 0;   // shortest period, samples
    size_t _maxLag = 0;   // longest period, samples
    std::unique_ptr<spectrum::RealFft> _fft;
    std::vector<float> _buffer;   // fft size: the window, zero padded; then the power spectrum
    std::vector<float> _re;
    std::vector<float> _im;
    std::vector<double> _nsdf;    // 0 .. _maxLag + 1
};

} // namespace kathos::pitch
