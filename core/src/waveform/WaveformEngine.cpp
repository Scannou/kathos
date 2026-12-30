//
//  WaveformEngine.cpp
//  kathos-core
//

#include "kathos/waveform/WaveformEngine.h"

#include "kathos/core/CleanSample.h"

#include <algorithm>
#include <cmath>

namespace kathos::waveform {

namespace {

// Long enough to bridge the periods of a bass note, so that the colour does not
// flicker with them.
constexpr double kBandFallSeconds = 0.02;

// A band's RMS level is taken over this many times what it is held for, as far as
// kHoldSeconds.
constexpr double kRmsHolds = 1.5;

double share(double seconds, double time) { return 1.0 - std::exp(-seconds / time); }

} // namespace

void WaveformEngine::configure(const EngineSettings& settings, double sampleRate) {
    if (sampleRate == _sampleRate && settings.channels == _settings.channels && settings.lowHz == _settings.lowHz &&
        settings.highHz == _settings.highHz) {
        return;
    }
    _settings = settings;
    _sampleRate = sampleRate;
    // The crossovers stay below half the sample rate, whatever that is.
    const double most = 0.45 * sampleRate;
    const double low = std::min(settings.lowHz, most), high = std::min(settings.highHz, most);
    _splitter.configure(sampleRate, low, high);
    _hold[BandLow] = kHoldSeconds;
    _hold[BandMid] = low > 0.0 ? std::min(kHoldSeconds, kHoldPeriods / low) : kHoldSeconds;
    _hold[BandHigh] = high > 0.0 ? std::min(kHoldSeconds, kHoldPeriods / high) : kHoldSeconds;
    reset();
}

void WaveformEngine::reset() {
    _splitter.reset();
    for (State& state : _states) state = {};
    _started = false;
}

// A single signal goes to both lanes: the band filters take pairs.
void WaveformEngine::laneSignals(const float* lr, size_t frames) {
    _signals.resize(frames * 2);
    for (size_t i = 0; i < frames; ++i) {
        const float l = cleanSample(lr[2 * i]), r = cleanSample(lr[2 * i + 1]);
        float a = l, b = r;
        switch (_settings.channels) {
            case ChannelsMidSide: a = 0.5f * (l + r); b = 0.5f * (l - r); break;
            case ChannelsMid: a = b = 0.5f * (l + r); break;
            case ChannelsLeft: b = l; break;
            case ChannelsRight: a = r; break;
            case ChannelsSide: a = b = 0.5f * (l - r); break;
            default: break;
        }
        _signals[2 * i] = a;
        _signals[2 * i + 1] = b;
    }
}

Column WaveformEngine::process(const float* lr, size_t frames) {
    Column column;
    if (frames > 0) {
        laneSignals(lr, frames);
        for (auto& band : _bandSignals) band.resize(frames * 2);
        _splitter.process(_signals.data(), frames, _bandSignals[BandLow].data(), _bandSignals[BandMid].data(),
                          _bandSignals[BandHigh].data());
    }
    const double seconds = _sampleRate > 0.0 ? static_cast<double>(frames) / _sampleRate : 0.0;
    const double follow = share(seconds, kHoldSeconds), fall = 1.0 - share(seconds, kBandFallSeconds);

    for (int l = 0; l < laneCount(_settings.channels); ++l) {
        State& state = _states[l];
        Lane& lane = column.lanes[l];
        const size_t at = static_cast<size_t>(l);
        if (!_started && frames > 0) state.last = _signals[at];
        Part part;
        part.min = part.max = state.last;
        part.seconds = seconds;
        double sum = 0.0;
        for (size_t i = 0; i < frames; ++i) {
            const float x = _signals[2 * i + at];
            part.min = std::min(part.min, x);
            part.max = std::max(part.max, x);
            sum += static_cast<double>(x) * x;
            state.highRun = x >= kFullScale ? state.highRun + 1 : 0;
            state.lowRun = x <= -kFullScale ? state.lowRun + 1 : 0;
            if (state.highRun >= kFullScaleRun) lane.overHigh = true;
            if (state.lowRun >= kFullScaleRun) lane.overLow = true;
        }
        if (frames > 0) {
            state.last = _signals[2 * (frames - 1) + at];
            const double count = static_cast<double>(frames);
            state.power += (sum / count - state.power) * follow;
            for (int b = 0; b < kBandCount; ++b) {
                double power = 0.0;
                part.bandMin[b] = part.bandMax[b] = _bandSignals[b][at];
                for (size_t i = 0; i < frames; ++i) {
                    const float x = _bandSignals[b][2 * i + at];
                    part.bandMin[b] = std::min(part.bandMin[b], x);
                    part.bandMax[b] = std::max(part.bandMax[b], x);
                    power += static_cast<double>(x) * x;
                }
                part.bands[b] = power / count;
                state.slow[b] += (part.bands[b] - state.slow[b]) * follow;
                state.fast[b] += (part.bands[b] - state.fast[b]) * share(seconds, std::min(kHoldSeconds, kRmsHolds * _hold[b]));
            }
            state.parts.push_back(part);
            // Those that began before the time to hold.
            double held = 0.0;
            for (const Part& p : state.parts) held += p.seconds;
            while (state.parts.size() > 1 && held - state.parts.front().seconds >= kHoldSeconds - 1e-9) {
                held -= state.parts.front().seconds;
                state.parts.pop_front();
            }
        }
        // How far all of it reached, and each band while it is held.
        float heldMin = part.min, heldMax = part.max;
        for (const Part& p : state.parts) {
            heldMin = std::min(heldMin, p.min);
            heldMax = std::max(heldMax, p.max);
        }
        float low = 0.0f, high = 0.0f;           // the bands together, each as long as it is held
        float longLow = 0.0f, longHigh = 0.0f;   // and all of them for kHoldSeconds
        double slow = 0.0, fast = 0.0;
        for (int b = 0; b < kBandCount; ++b) {
            float bandMin = 0.0f, bandMax = 0.0f, longMin = 0.0f, longMax = 0.0f;
            double most = 0.0, age = 0.0;
            for (auto p = state.parts.rbegin(); p != state.parts.rend(); ++p) {
                const bool newest = p == state.parts.rbegin();
                longMin = newest ? p->bandMin[b] : std::min(longMin, p->bandMin[b]);
                longMax = newest ? p->bandMax[b] : std::max(longMax, p->bandMax[b]);
                if (newest || age < _hold[b] - 1e-9) {
                    bandMin = longMin;
                    bandMax = longMax;
                    most = std::max(most, p->bands[b]);
                }
                age += p->seconds;
            }
            lane.bandMin[b] = bandMin;
            lane.bandMax[b] = bandMax;
            low += bandMin;
            high += bandMax;
            longLow += longMin;
            longHigh += longMax;
            slow += state.slow[b];
            fast += state.fast[b];
            state.bands[b] = std::max(most, state.bands[b] * fall);
        }
        // The bands need not peak together, so they may add up to more than all of
        // it reached; and the filters shift their phases, so they may add up to
        // less, by the same share now as over the longer time. A steady sound thus
        // stays as tall as it was held, and only what a band let go of falls away.
        if (heldMin < longLow && longLow < 0.0f) low *= heldMin / longLow;
        if (heldMax > longHigh && longHigh > 0.0f) high *= heldMax / longHigh;
        lane.min = std::clamp(low, heldMin, part.min);
        lane.max = std::clamp(high, part.max, heldMax);
        // The level of it all, moved as quickly as the bands it is made of. As a
        // ratio, because near a crossover the bands' powers do not add up to it.
        lane.rms = static_cast<float>(std::sqrt(slow > 0.0 ? state.power * fast / slow : state.power));
        for (int b = 0; b < kBandCount; ++b) lane.bands[b] = static_cast<float>(state.bands[b]);
    }
    if (frames > 0) _started = true;
    return column;
}

} // namespace kathos::waveform
