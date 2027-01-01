//
//  BassLine.cpp
//  kathos-core
//

#include "kathos/tuner/BassLine.h"

#include <algorithm>
#include <cmath>

namespace kathos::tuner {

namespace {
    constexpr double kPi = 3.14159265358979323846;
    // The analysis runs at about this rate: what would fold onto the bass from
    // there is 75 dB down after the low-pass.
    constexpr double kAnalysisRate = 3000.0;
    constexpr double kLowPassHz = 300.0;
    constexpr size_t kFftSize = 2048;
    // Peaks looked at, the loudest ones.
    constexpr size_t kMaxPeaks = 6;
    // How much of the newest step the line's slope takes on.
    constexpr double kSlopeShare = 0.35;
    constexpr double kFloorDb = -140.0;

    double centsBetween(double from, double to) { return 1200.0 * std::log2(to / from); }
}

void BassLine::configure(double sampleRate, double gateDb, double historySeconds) {
    _gateDb = gateDb;
    _historySeconds = historySeconds;
    _rate = 0.0;
    _ring.clear();
    if (!(sampleRate > 4.0 * kLowPassHz)) {
        reset();
        return;
    }
    _keepEvery = std::max<size_t>(1, static_cast<size_t>(sampleRate / kAnalysisRate));
    _rate = sampleRate / static_cast<double>(_keepEvery);
    // Butterworth, 4th order: two sections with these Qs.
    const double qs[2] = {0.5411961, 1.3065630};
    for (int i = 0; i < 2; ++i) {
        const double w = 2.0 * kPi * kLowPassHz / sampleRate;
        const double alpha = std::sin(w) / (2.0 * qs[i]);
        const double c = std::cos(w);
        const double a0 = 1.0 + alpha;
        Biquad& b = _lowPass[i];
        b.b0 = (1.0 - c) / 2.0 / a0;
        b.b1 = (1.0 - c) / a0;
        b.b2 = b.b0;
        b.a1 = -2.0 * c / a0;
        b.a2 = (1.0 - alpha) / a0;
    }

    const size_t window = std::min(kFftSize, static_cast<size_t>(std::lround(_rate * kWindowSeconds)));
    _ring.assign(window, 0.0f);
    _window.resize(window);
    double sum = 0.0;
    for (size_t i = 0; i < window; ++i) {
        const double v = 0.5 - 0.5 * std::cos(2.0 * kPi * (static_cast<double>(i) + 0.5) / static_cast<double>(window));
        _window[i] = static_cast<float>(v);
        sum += v;
    }
    _toRms = std::sqrt(2.0) / sum;   // 2 / sum for its amplitude
    if (!_fft) _fft = spectrum::RealFft::create(kFftSize);
    _frame.assign(kFftSize, 0.0f);
    _re.resize(kFftSize / 2 + 1);
    _im.resize(kFftSize / 2 + 1);
    const double binHz = _rate / static_cast<double>(kFftSize);
    _firstBin = static_cast<size_t>(std::ceil(kMinHz / binHz)) - 1;
    const size_t last = static_cast<size_t>(std::floor(kMaxHz / binHz)) + 1;
    _db.assign(last - _firstBin + 1, kFloorDb);
    _peaks.reserve(_db.size());
    reset();
}

void BassLine::reset() {
    for (Biquad& b : _lowPass) b.s1 = b.s2 = 0.0;
    std::fill(_ring.begin(), _ring.end(), 0.0f);
    _sinceKept = 0;
    _ringPos = 0;
    _filled = 0;
    _untilHop = _rate * kHopSeconds;
    _hz = 0.0;
    _slope = 0.0;
    _loudestDb = -200.0;
    _history.clear();
}

void BassLine::trim(double now) {
    while (!_history.empty() && _history.front().time < now - _historySeconds) _history.pop_front();
}

void BassLine::keep(float sample, double time) {
    if (_ring.empty() || !_fft) return;
    _ring[_ringPos] = sample;
    _ringPos = _ringPos + 1 == _ring.size() ? 0 : _ringPos + 1;
    if (_filled < _ring.size()) ++_filled;
    _untilHop -= 1.0;
    if (_untilHop > 0.0) return;
    _untilHop += _rate * kHopSeconds;
    if (_filled == _ring.size()) analyse(time);
}

void BassLine::analyse(double time) {
    const size_t size = _ring.size();
    for (size_t i = 0, at = _ringPos; i < size; ++i) {
        _frame[i] = _ring[at] * _window[i];
        at = at + 1 == size ? 0 : at + 1;
    }
    _fft->forward(_frame.data(), _re.data(), _im.data());
    for (size_t i = 0; i < _db.size(); ++i) {
        const double re = _re[_firstBin + i], im = _im[_firstBin + i];
        const double rms = std::sqrt(re * re + im * im) * _toRms;
        _db[i] = rms > 1e-7 ? 20.0 * std::log10(rms) : kFloorDb;
    }
    findPeaks();

    BassReading r;
    r.time = time - 0.5 * static_cast<double>(size) / _rate;
    if (const Peak* next = follow()) {
        const double step = _hz > 0.0 ? centsBetween(_hz, next->hz) : 0.0;
        if (_hz > 0.0 && std::fabs(step - _slope) <= kReachCents) {
            _slope = std::clamp(_slope + (step - _slope) * kSlopeShare, -kMaxSlopeCents, kMaxSlopeCents);
        } else {
            _slope = 0.0;
            if (++_line == 0) _line = 1;
        }
        _hz = next->hz;
        r.hz = static_cast<float>(next->hz);
        r.levelDb = static_cast<float>(next->db);
        r.strength = static_cast<float>(std::clamp(1.0 + (next->weight - _loudestDb) / kBelowLoudestDb, 0.0, 1.0));
        r.line = _line;
    } else {
        _hz = 0.0;
    }
    _history.push_back(r);
    trim(time);
}

void BassLine::findPeaks() {
    _peaks.clear();
    const double binHz = _rate / static_cast<double>(kFftSize);
    for (size_t i = 1; i + 1 < _db.size(); ++i) {
        const double below = _db[i - 1], at = _db[i], above = _db[i + 1];
        if (at < _gateDb || !(at > below) || at < above) continue;
        // The top of the parabola through the three.
        const double bend = below - 2.0 * at + above;
        const double offset = bend < 0.0 ? 0.5 * (below - above) / bend : 0.0;
        Peak p;
        p.hz = (static_cast<double>(_firstBin + i) + offset) * binHz;
        p.db = at - 0.25 * (below - above) * offset;
        p.weight = p.db - kLeanDbPerOctave * std::max(0.0, std::log2(p.hz / kLeanAboveHz));
        _peaks.push_back(p);
    }
    const size_t count = std::min(kMaxPeaks, _peaks.size());
    std::partial_sort(_peaks.begin(), _peaks.begin() + static_cast<std::ptrdiff_t>(count), _peaks.end(),
                      [](const Peak& a, const Peak& b) { return a.weight > b.weight; });
    _peaks.resize(count);
    _loudestDb = std::max(_loudestDb - kForgetDbPerSecond * kHopSeconds, count > 0 ? _peaks.front().weight : -200.0);
    while (!_peaks.empty() && _peaks.back().weight < _loudestDb - kBelowLoudestDb) _peaks.pop_back();
}

const BassLine::Peak* BassLine::follow() const {
    if (_peaks.empty()) return nullptr;
    const Peak* loudest = &_peaks.front();
    if (!(_hz > 0.0)) return loudest;
    const Peak* next = nullptr;
    double nearest = kReachCents;
    for (const Peak& p : _peaks) {
        const double away = std::fabs(centsBetween(_hz, p.hz) - _slope);
        if (away <= nearest) {
            nearest = away;
            next = &p;
        }
    }
    return next && next->weight >= loudest->weight - kSwitchDb ? next : loudest;
}

} // namespace kathos::tuner
