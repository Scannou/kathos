//
//  TunerEngine.cpp
//  kathos-core
//

#include "kathos/tuner/TunerEngine.h"

#include "kathos/core/CleanSample.h"
#include "kathos/pitch/Notes.h"

#include <algorithm>
#include <cmath>

namespace kathos::tuner {

namespace {
    // Fewest readings after the attack for a settled value (50 ms).
    constexpr size_t kMinSettleReadings = 5;
}

void TunerEngine::configure(const EngineSettings& settings, double sampleRate) {
    _settings = settings;
    _sampleRate = sampleRate;
    _detector.configure(sampleRate, settings.minHz, settings.maxHz);
    const size_t window = _detector.windowSize();
    _hop = sampleRate > 0.0 ? std::max<size_t>(1, static_cast<size_t>(std::lround(sampleRate * kHopSeconds))) : 0;
    _ring.assign(window, 0.0f);
    _window.assign(window, 0.0f);
    _lowRing.assign(window, 0.0f);
    _lowWindow.assign(window, 0.0f);
    // Butterworth: two sections with these Qs.
    const double qs[2] = {0.5411961, 1.3065630};
    for (int i = 0; i < 2 && sampleRate > 0.0; ++i) {
        const double w = 2.0 * 3.14159265358979323846 * kLowPassHz / sampleRate;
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
    if (settings.bassLine) _bassLine.configure(sampleRate, settings.gateDb, settings.historySeconds);
    reset();
}

void TunerEngine::update(const EngineSettings& settings) {
    const bool window = settings.minHz != _settings.minHz || settings.maxHz != _settings.maxHz;
    if (window) {
        configure(settings, _sampleRate);
        return;
    }
    if (settings.bassLine && (!_settings.bassLine || settings.historySeconds != _settings.historySeconds)) {
        _bassLine.configure(_sampleRate, settings.gateDb, settings.historySeconds);
    }
    if (!settings.bassLine) _bassLine.reset();
    _bassLine.setGate(settings.gateDb);
    _settings = settings;
    trim();
}

void TunerEngine::reset() {
    std::fill(_ring.begin(), _ring.end(), 0.0f);
    std::fill(_lowRing.begin(), _lowRing.end(), 0.0f);
    for (Biquad& b : _lowPass) b.s1 = b.s2 = 0.0;
    _ringPos = 0;
    _filled = 0;
    _sinceHop = 0;
    _history.clear();
    _segments.clear();
    _bassLine.reset();
    _tracking = false;
    _hasNote = false;
    _pendingCount = 0;
    _levelDb = -120.0;
}

void TunerEngine::process(const float* frames, size_t count, int channels) {
    if (_hop == 0 || _ring.empty()) {
        if (_sampleRate > 0.0) idle(static_cast<double>(count) / _sampleRate);
        return;
    }
    const size_t size = _ring.size();
    const bool stereo = channels >= 2;
    for (size_t i = 0; i < count; ++i) {
        const float v = stereo ? 0.5f * (cleanSample(frames[2 * i]) + cleanSample(frames[2 * i + 1]))
                               : cleanSample(frames[i]);
        _ring[_ringPos] = v;
        _lowRing[_ringPos] = _lowPass[1].run(_lowPass[0].run(v));
        _ringPos = _ringPos + 1 == size ? 0 : _ringPos + 1;
        if (_filled < size) ++_filled;
        _time += 1.0 / _sampleRate;
        if (_settings.bassLine) _bassLine.push(v, _time);
        if (++_sinceHop >= _hop) {
            _sinceHop = 0;
            if (_filled == size) analyse();
        }
    }
}

void TunerEngine::idle(double seconds) {
    if (!(seconds > 0.0)) return;
    _time += seconds;
    releaseIfQuiet();
    trim();
}

void TunerEngine::analyse() {
    const size_t size = _ring.size();
    // Oldest first: from the write position round to it.
    std::copy(_ring.begin() + static_cast<std::ptrdiff_t>(_ringPos), _ring.end(), _window.begin());
    std::copy(_ring.begin(), _ring.begin() + static_cast<std::ptrdiff_t>(_ringPos),
              _window.begin() + static_cast<std::ptrdiff_t>(size - _ringPos));
    pitch::PitchEstimate estimate = _detector.analyze(_window.data());

    // A low note (or none): measure again without what lies above the bass.
    if (!estimate.voiced() || estimate.hz < kRefineBelowHz) {
        std::copy(_lowRing.begin() + static_cast<std::ptrdiff_t>(_ringPos), _lowRing.end(), _lowWindow.begin());
        std::copy(_lowRing.begin(), _lowRing.begin() + static_cast<std::ptrdiff_t>(_ringPos),
                  _lowWindow.begin() + static_cast<std::ptrdiff_t>(size - _ringPos));
        const pitch::PitchEstimate low = _detector.analyze(_lowWindow.data());
        if (low.voiced() && low.hz < kRefineBelowHz) {
            const bool near = estimate.voiced() && std::fabs(1200.0 * std::log2(low.hz / estimate.hz)) <= kRefineCents;
            const bool found = !estimate.voiced() && low.clarity >= kRefineClarity;
            if (near || found) {
                // The level stays the whole input's: the gate is about it.
                estimate.hz = low.hz;
                estimate.clarity = low.clarity;
            }
        }
    }
    take(estimate, _time);
}

void TunerEngine::take(const pitch::PitchEstimate& estimate, double time) {
    _levelDb = estimate.rms > 1e-6 ? 20.0 * std::log10(estimate.rms) : -120.0;
    // A doubtful reading is no pitch: what is shown stays as it was.
    const bool voiced = estimate.voiced() && estimate.clarity >= kConfidentClarity && _levelDb >= _settings.gateDb;

    Reading r;
    r.time = time;
    r.note = _note;
    r.segment = _tracking ? _segments.back().id : 0;

    if (voiced) {
        const double note = pitch::noteFromHz(estimate.hz, _settings.referenceHz);
        if (_tracking && std::fabs(note - _note) <= 0.5 + kHysteresis) {
            _pendingCount = 0;
            accept(estimate, note, time);
            return;
        }
        // Another note, or the first after silence: it has to hold.
        const int candidate = static_cast<int>(std::lround(note));
        if (_pendingCount > 0 && candidate == _pendingNote) {
            ++_pendingCount;
        } else {
            _pendingNote = candidate;
            _pendingCount = 1;
        }
        if (_pendingCount >= (_tracking ? kConfirmReadings : kConfirmFromSilence)) {
            _pendingCount = 0;
            if (_tracking) endSegment();
            startSegment(candidate, time);
            accept(estimate, note, time);
            return;
        }
    } else {
        _pendingCount = 0;
    }

    // No pitch, or one not confirmed yet: a gap in the line.
    _history.push_back(r);
    releaseIfQuiet();
    trim();
}

void TunerEngine::accept(const pitch::PitchEstimate& estimate, double note, double time) {
    const double hz = estimate.hz;
    const double cents = (note - _note) * 100.0;
    const bool first = _segments.back().end <= _segments.back().start;
    if (first) {
        _smoothed = cents;
    } else {
        const double a = 1.0 - std::exp(-kHopSeconds / std::max(1e-3, _settings.responseSeconds));
        _smoothed += (cents - _smoothed) * a;
    }
    _lastVoiced = time;

    Reading r;
    r.time = time;
    r.hz = static_cast<float>(hz);
    r.cents = static_cast<float>(cents);
    r.note = _note;
    r.segment = _segments.back().id;
    r.clarity = static_cast<float>(estimate.clarity);
    _history.push_back(r);

    Segment& s = _segments.back();
    s.end = time;
    if (r.confident()) {
        ++s.confident;
        s.meanCents += (r.cents - s.meanCents) / static_cast<float>(s.confident);
    }
    settle(s);
    trim();
}

void TunerEngine::startSegment(int note, double time) {
    _tracking = true;
    _hasNote = true;
    _note = note;
    Segment s;
    s.id = _nextSegment++;
    if (_nextSegment == 0) _nextSegment = 1;
    s.note = note;
    s.start = time;
    s.end = time - 1.0;   // marks "no reading yet" for accept()
    _segments.push_back(s);
}

void TunerEngine::endSegment() {
    _tracking = false;
}

void TunerEngine::releaseIfQuiet() {
    if (_tracking && _time - _lastVoiced > kReleaseSeconds) endSegment();
}

void TunerEngine::settle(Segment& segment) {
    const double from = std::max(segment.start + kAttackSeconds, segment.end - kSettleSeconds);
    _scratch.clear();
    for (auto it = _history.rbegin(); it != _history.rend() && it->time >= from; ++it) {
        if (it->segment == segment.id && it->voiced()) _scratch.push_back(it->cents);
    }
    if (_scratch.size() < kMinSettleReadings) return;
    const auto mid = _scratch.begin() + static_cast<std::ptrdiff_t>(_scratch.size() / 2);
    std::nth_element(_scratch.begin(), mid, _scratch.end());
    double median = *mid;
    if (_scratch.size() % 2 == 0) {
        const float below = *std::max_element(_scratch.begin(), mid);
        median = 0.5 * (median + below);
    }
    segment.hasSettled = true;
    segment.settledCents = static_cast<float>(median);
}

void TunerEngine::trim() {
    const double oldest = _time - _settings.historySeconds;
    while (!_history.empty() && _history.front().time < oldest) _history.pop_front();
    _bassLine.trim(_time);
    // The tracked note's segment stays however long it lasts.
    while (_segments.size() > (_tracking ? 1u : 0u) && _segments.front().end < oldest) _segments.pop_front();
}

Snapshot TunerEngine::snapshot() const {
    Snapshot s;
    s.time = _time;
    s.levelDb = _levelDb;
    s.hasNote = _hasNote && !_segments.empty();
    if (!s.hasNote) return s;
    const Segment& last = _segments.back();
    s.active = _tracking;
    s.note = last.note;
    // Frequencies from the values shown as cents, so a readout's Hz and
    // cents never disagree (the latest raw estimate moves ahead of the
    // smoothed cents while the pitch moves).
    s.hz = pitch::hzFromNote(last.note + _smoothed / 100.0, _settings.referenceHz);
    s.cents = _smoothed;
    s.hasSettled = last.hasSettled;
    s.settledCents = last.settledCents;
    s.settledHz = pitch::hzFromNote(last.note + last.settledCents / 100.0, _settings.referenceHz);
    s.steady = steady();
    return s;
}

bool TunerEngine::steady() const {
    if (!_tracking || _segments.empty()) return false;
    const uint32_t id = _segments.back().id;
    float lo = 1e9f, hi = -1e9f;
    int count = 0;
    for (auto it = _history.rbegin(); it != _history.rend() && it->time >= _time - kSteadySeconds; ++it) {
        if (it->segment != id || !it->confident()) return false;
        lo = std::min(lo, it->cents);
        hi = std::max(hi, it->cents);
        ++count;
    }
    // Nearly every hop in the span, all close together.
    return count >= static_cast<int>(kSteadySeconds / kHopSeconds * 0.8) && hi - lo <= kSteadySpreadCents;
}

} // namespace kathos::tuner
