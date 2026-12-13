//
//  TunerEngine.cpp
//  kathos-core
//

#include "kathos/tuner/TunerEngine.h"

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
    reset();
}

void TunerEngine::update(const EngineSettings& settings) {
    const bool window = settings.minHz != _settings.minHz || settings.maxHz != _settings.maxHz;
    if (window) {
        configure(settings, _sampleRate);
        return;
    }
    _settings = settings;
    trim();
}

void TunerEngine::reset() {
    std::fill(_ring.begin(), _ring.end(), 0.0f);
    _ringPos = 0;
    _filled = 0;
    _sinceHop = 0;
    _history.clear();
    _segments.clear();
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
        const float v = stereo ? 0.5f * (frames[2 * i] + frames[2 * i + 1]) : frames[i];
        _ring[_ringPos] = v;
        _ringPos = _ringPos + 1 == size ? 0 : _ringPos + 1;
        if (_filled < size) ++_filled;
        _time += 1.0 / _sampleRate;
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
    take(_detector.analyze(_window.data()), _time);
}

void TunerEngine::take(const pitch::PitchEstimate& estimate, double time) {
    _levelDb = estimate.rms > 1e-6 ? 20.0 * std::log10(estimate.rms) : -120.0;
    const bool voiced = estimate.voiced() && _levelDb >= _settings.gateDb;

    Reading r;
    r.time = time;
    r.note = _note;
    r.segment = _tracking ? _segments.back().id : 0;

    if (voiced) {
        const double note = pitch::noteFromHz(estimate.hz, _settings.referenceHz);
        if (_tracking && std::fabs(note - _note) <= 0.5 + kHysteresis) {
            _pendingCount = 0;
            accept(estimate.hz, note, time);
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
            accept(estimate.hz, note, time);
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

void TunerEngine::accept(double hz, double note, double time) {
    const double cents = (note - _note) * 100.0;
    const bool first = _segments.back().end <= _segments.back().start;
    if (first) {
        _smoothed = cents;
    } else {
        const double a = 1.0 - std::exp(-kHopSeconds / std::max(1e-3, _settings.responseSeconds));
        _smoothed += (cents - _smoothed) * a;
    }
    _lastVoiced = time;
    _lastHz = hz;

    Reading r;
    r.time = time;
    r.hz = static_cast<float>(hz);
    r.cents = static_cast<float>(cents);
    r.note = _note;
    r.segment = _segments.back().id;
    _history.push_back(r);

    Segment& s = _segments.back();
    s.end = time;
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
    s.hz = _lastHz;
    s.cents = _smoothed;
    s.hasSettled = last.hasSettled;
    s.settledCents = last.settledCents;
    return s;
}

} // namespace kathos::tuner
