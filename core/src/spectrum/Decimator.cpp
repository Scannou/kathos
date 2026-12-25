//
//  Decimator.cpp
//  kathos-core
//

#include "kathos/spectrum/Decimator.h"

#include "kathos/core/CleanSample.h"

#include <cmath>

namespace kathos::spectrum {

namespace {
    constexpr double kPi = 3.14159265358979323846;
    // Filter length in samples of the lower rate, and the Kaiser window's
    // beta: they give the figures in the header (DecimatorTests).
    constexpr size_t kSpan = 12;
    constexpr double kBeta = 10.0;

    // Modified Bessel function of the first kind, order 0 (series form).
    double besselI0(double x) {
        double sum = 1.0, term = 1.0;
        for (int k = 1; k < 50; ++k) {
            term *= x * x / (4.0 * k * k);
            sum += term;
        }
        return sum;
    }

    // Four sums side by side, which the compiler turns into one vector (it
    // may not reorder a single one). `n` is a multiple of 4.
    float dot(const float* a, const float* b, size_t n) {
        float s[4] = {};
        for (size_t i = 0; i < n; i += 4) {
            for (size_t j = 0; j < 4; ++j) s[j] += a[i + j] * b[i + j];
        }
        return (s[0] + s[1]) + (s[2] + s[3]);
    }
}

void Decimator::configure(size_t factor) {
    _factor = std::max<size_t>(factor, 2);
    const size_t n = kSpan * _factor;
    std::vector<double> h(n);
    const double centre = static_cast<double>(n - 1) / 2.0;   // between two taps
    double sum = 0.0;
    for (size_t i = 0; i < n; ++i) {
        const double x = static_cast<double>(i) - centre;
        const double t = kPi * x / static_cast<double>(_factor);
        const double r = x / centre;
        h[i] = std::sin(t) / t * besselI0(kBeta * std::sqrt(std::max(0.0, 1.0 - r * r)));
        sum += h[i];
    }
    _taps.resize(n);
    for (size_t i = 0; i < n; ++i) _taps[i] = static_cast<float>(h[i] / sum);
    _history.assign(n - 1 + kBlock, 0.0f);
    _out.assign(2 * (kBlock / _factor + 1), 0.0f);
    reset();
}

void Decimator::reset() {
    std::fill(_history.begin(), _history.end(), 0.0f);
    _untilNext = _factor - 1;
}

size_t Decimator::process(const float* lr, size_t frames) {
    if (_taps.empty()) return 0;
    const size_t past = _taps.size() - 1;
    // A broken sample would otherwise spread over the whole filter.
    for (size_t i = 0; i < frames; ++i) {
        _history[past + i] = 0.5f * (cleanSample(lr[2 * i]) + cleanSample(lr[2 * i + 1]));
    }
    size_t made = 0;
    size_t at = _untilNext;
    for (; at < frames; at += _factor) {
        // The taps are symmetric: no need to reverse them.
        const float v = dot(_history.data() + at, _taps.data(), _taps.size());
        _out[2 * made] = _out[2 * made + 1] = v;
        ++made;
    }
    _untilNext = at - frames;
    const auto end = _history.begin() + static_cast<std::ptrdiff_t>(frames);
    std::copy(end, end + static_cast<std::ptrdiff_t>(past), _history.begin());
    return made;
}

} // namespace kathos::spectrum
