//
//  PitchDetector.cpp
//  kathos-core
//

#include "kathos/pitch/PitchDetector.h"

#include <algorithm>
#include <cmath>

namespace kathos::pitch {

namespace {
    // Window length in periods of the lowest pitch. The NSDF needs two; a
    // little more keeps the lowest notes' peak clear of the window's end.
    constexpr double kWindowPeriods = 2.2;
}

void PitchDetector::configure(double sampleRate, double minHz, double maxHz) {
    _sampleRate = sampleRate;
    _minHz = minHz;
    _maxHz = maxHz;
    _window = 0;
    _fft.reset();
    if (!(sampleRate > 0.0) || !(minHz > 0.0) || !(maxHz > minHz)) return;

    // The FFT's size caps the window (the correlation needs it zero padded
    // to twice its length).
    const size_t maxWindow = spectrum::kMaxFftSize / 2;
    _window = std::min(maxWindow, static_cast<size_t>(std::ceil(sampleRate / minHz * kWindowPeriods)));
    _maxLag = std::min(_window / 2, static_cast<size_t>(std::ceil(sampleRate / minHz)) + 1);
    _minLag = std::max<size_t>(2, static_cast<size_t>(std::floor(sampleRate / maxHz)));
    if (_minLag + 2 >= _maxLag) {
        _window = 0;
        return;
    }

    size_t fftSize = spectrum::kMinFftSize;
    while (fftSize < 2 * _window) fftSize *= 2;
    _fft = spectrum::RealFft::create(fftSize);
    if (!_fft) {
        _window = 0;
        return;
    }
    _buffer.assign(fftSize, 0.0f);
    _re.assign(fftSize / 2 + 1, 0.0f);
    _im.assign(fftSize / 2 + 1, 0.0f);
    _nsdf.assign(_maxLag + 2, 0.0);
}

PitchEstimate PitchDetector::analyze(const float* samples) {
    PitchEstimate out;
    if (_window == 0 || !_fft) return out;
    const size_t n = _window;
    const size_t fftSize = _fft->size();

    // Without its DC offset; the level on the way.
    double mean = 0.0;
    for (size_t i = 0; i < n; ++i) mean += samples[i];
    mean /= static_cast<double>(n);
    double energy = 0.0;
    for (size_t i = 0; i < n; ++i) {
        const float v = samples[i] - static_cast<float>(mean);
        _buffer[i] = v;
        energy += static_cast<double>(v) * v;
    }
    std::fill(_buffer.begin() + static_cast<std::ptrdiff_t>(n), _buffer.end(), 0.0f);
    out.rms = std::sqrt(energy / static_cast<double>(n));
    if (energy <= 1e-12) return out;

    // Autocorrelation r(tau) = sum x[j] x[j + tau]: the inverse transform of
    // the power spectrum. The power spectrum is real and even, so its
    // inverse is its forward transform over N, real part.
    _fft->forward(_buffer.data(), _re.data(), _im.data());
    const size_t half = fftSize / 2;
    for (size_t k = 0; k <= half; ++k) {
        _buffer[k] = _re[k] * _re[k] + _im[k] * _im[k];
    }
    for (size_t k = 1; k < half; ++k) _buffer[fftSize - k] = _buffer[k];
    _fft->forward(_buffer.data(), _re.data(), _im.data());
    const double scale = 1.0 / static_cast<double>(fftSize);

    // NSDF n(tau) = 2 r(tau) / m(tau), m(tau) = sum (x[j]^2 + x[j + tau]^2)
    // over the overlap, which shrinks by one sample at each end per lag.
    // `samples` minus the mean is rebuilt on the fly: _buffer is gone.
    const auto x = [&](size_t i) { return static_cast<double>(samples[i]) - mean; };
    double m = 2.0 * energy;
    for (size_t tau = 0; tau <= _maxLag + 1; ++tau) {
        if (tau > 0) {
            const double a = x(tau - 1);
            const double b = x(n - tau);
            m -= a * a + b * b;
        }
        const double r = _re[tau] * scale;
        // Input so loud that the float spectrum overflows has no correlation
        // to read. The search below never ends on a NaN.
        _nsdf[tau] = m > 1e-12 && std::isfinite(r) ? 2.0 * r / m : 0.0;
    }

    // Key maxima: the highest point of each positive lobe after the lobe
    // around lag 0.
    size_t tau = 1;
    while (tau <= _maxLag && _nsdf[tau] > 0.0) ++tau;
    size_t keys[64];
    size_t keyCount = 0;
    double highest = 0.0;
    while (tau <= _maxLag && keyCount < std::size(keys)) {
        while (tau <= _maxLag && _nsdf[tau] <= 0.0) ++tau;
        if (tau > _maxLag) break;
        size_t best = tau;
        while (tau <= _maxLag && _nsdf[tau] > 0.0) {
            if (_nsdf[tau] > _nsdf[best]) best = tau;
            ++tau;
        }
        // A lobe cut off by the lag limit may not have reached its top.
        if (tau > _maxLag && best == _maxLag) break;
        if (best < _minLag) continue;
        keys[keyCount++] = best;
        highest = std::max(highest, _nsdf[best]);
    }
    if (keyCount == 0) return out;

    const double threshold = kPeakThreshold * highest;
    for (size_t i = 0; i < keyCount; ++i) {
        const size_t k = keys[i];
        if (_nsdf[k] < threshold) continue;
        // Between samples: the top of the parabola through the peak and its
        // neighbours.
        const double a = _nsdf[k - 1];
        const double b = _nsdf[k];
        const double c = _nsdf[k + 1];
        const double denom = a - 2.0 * b + c;
        double shift = 0.0;
        double peak = b;
        if (denom < 0.0) {
            shift = std::clamp(0.5 * (a - c) / denom, -0.5, 0.5);
            peak = b - 0.25 * (a - c) * shift;
        }
        const double period = static_cast<double>(k) + shift;
        out.clarity = std::min(1.0, peak);
        if (out.clarity < kMinClarity) return out;
        const double hz = _sampleRate / period;
        if (hz < _minHz * 0.97 || hz > _maxHz * 1.03) return out;
        out.hz = hz;
        return out;
    }
    return out;
}

} // namespace kathos::pitch
