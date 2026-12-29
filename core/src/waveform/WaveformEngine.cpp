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

// Long enough to bridge the periods of a bass note, so that neither the RMS
// level nor the colour flickers with them.
constexpr double kRmsSeconds = 0.025;
constexpr double kBandFallSeconds = 0.02;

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
    _splitter.configure(sampleRate, std::min(settings.lowHz, most), std::min(settings.highHz, most));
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
    const double follow = 1.0 - std::exp(-seconds / kRmsSeconds), fall = std::exp(-seconds / kBandFallSeconds);

    for (int l = 0; l < laneCount(_settings.channels); ++l) {
        State& state = _states[l];
        Lane& lane = column.lanes[l];
        const size_t at = static_cast<size_t>(l);
        if (!_started && frames > 0) state.last = _signals[at];
        Part part{state.last, state.last, {}, seconds};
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
                for (size_t i = 0; i < frames; ++i) {
                    const double x = _bandSignals[b][2 * i + at];
                    power += x * x;
                }
                part.bands[b] = power / count;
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
        lane.min = part.min;
        lane.max = part.max;
        double most[kBandCount] = {};
        for (const Part& p : state.parts) {
            lane.min = std::min(lane.min, p.min);
            lane.max = std::max(lane.max, p.max);
            for (int b = 0; b < kBandCount; ++b) most[b] = std::max(most[b], p.bands[b]);
        }
        for (int b = 0; b < kBandCount; ++b) state.bands[b] = std::max(most[b], state.bands[b] * fall);
        lane.rms = static_cast<float>(std::sqrt(state.power));
        for (int b = 0; b < kBandCount; ++b) lane.bands[b] = static_cast<float>(state.bands[b]);
    }
    if (frames > 0) _started = true;
    return column;
}

} // namespace kathos::waveform
