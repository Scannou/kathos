//
//  Data.cpp
//  kathos-pictures
//

#include "Data.h"

#include <kathos/tuner/TunerSettings.h>

#include <algorithm>
#include <cmath>
#include <cstdint>

using namespace kathos::compass;
using namespace kathos::meter;

namespace pictures {

namespace {

constexpr double kPi = 3.14159265358979323846;

ChannelReading reading(float peak, float hold, float rms, float needle, bool clip = false) {
    ChannelReading r;
    r.peakDb = peak;
    r.holdDb = hold;
    r.rmsDb = rms;
    r.maxDb = hold;
    r.needleDb = needle;
    r.clip = clip;
    return r;
}

// Deterministic readings for the offscreen picture gallery. The real plugins
// fill this through MeterEngine; these samples only make the new row and trace
// visible in layout and colour checks.
void finishMeterReadings(Snapshot &s) {
    s.psrValid = std::isfinite(s.shortTerm) && s.truePeakMaxDb > -99;
    s.psrDb = s.psrValid ? static_cast<float>(s.truePeakMaxDb - s.shortTerm) : 0.0f;
    if (s.history.empty()) {
        for (size_t i = 0; i < LoudnessHistory::kCapacity; ++i) {
            const double x = static_cast<double>(i);
            s.history.push(-16.0 + 4.0 * std::sin(x * 0.071) + 2.0 * std::sin(x * 0.019));
        }
    }
    s.history.setCurrent(s.shortTerm, !s.psrValid);
}

} // namespace

void play(CompassEngine& engine, const std::vector<CompassNote>& notes, double seconds) {
    const size_t frames = static_cast<size_t>(seconds * kSampleRate);
    std::vector<float> lr(frames * 2);
    for (size_t i = 0; i < frames; ++i) {
        const double t = static_cast<double>(i) / kSampleRate;
        double v = 0.0;
        for (const CompassNote& n : notes) {
            const double hz = 440.0 * std::pow(2.0, (n.midi - 69.0) / 12.0);
            for (int k = 1; k <= 5; ++k) v += n.amplitude / k * std::sin(2.0 * kPi * hz * k * t);
        }
        lr[2 * i] = lr[2 * i + 1] = static_cast<float>(v);
    }
    engine.process(lr.data(), frames);
}

std::unique_ptr<kathos::tuner::TunerEngine> play(const TunerSound& sound, bool bassLine) {
    using namespace kathos::tuner;
    auto engine = std::make_unique<TunerEngine>();
    kathos::tuner::EngineSettings settings = engineSettings(TunerSettings());
    settings.bassLine = bassLine;
    engine->configure(settings, kSampleRate);
    double phase = 0.0;
    for (const TunerTone& tone : sound) {
        const size_t frames = static_cast<size_t>(tone.seconds * kSampleRate);
        std::vector<float> mono(frames);
        for (size_t i = 0; i < frames; ++i) {
            const double t = static_cast<double>(i) / kSampleRate;
            const double cents = tone.from + (tone.to - tone.from) * t / tone.seconds + tone.vibrato * std::sin(2 * kPi * 5 * t);
            phase += 2 * kPi * 440.0 * std::pow(2.0, (tone.note - 69 + cents / 100.0) / 12.0) / kSampleRate;
            if (tone.note > 0) mono[i] = static_cast<float>(0.2 * (std::sin(phase) + 0.4 * std::sin(2 * phase)));
        }
        engine->process(mono.data(), frames, 1);
    }
    return engine;
}

TunerSound tunerTune() {
    return {
        {45, 1.2, 2, 2},       {47, 0.8, -14, -11},    {48, 0.6, 60, 0},          {48, 1.0, 0, 1, 18},
        {0, 0.5, 0, 0},        {52, 0.9, 5, 5},        {52, 0.4, 5, -45},         {64, 0.12, 0, 0},
        {66, 0.7, -2, -2},     {57, 0.06, 0, 0},       {58, 0.05, 0, 0},          {59, 0.06, 0, 0},
        {61, 1.4, 12, -20, 6}, {54, 1.1, 0.4, 0.4},
    };
}

Snapshot musicReadings() {
    Snapshot s;
    s.ch[0] = reading(-5.3f, -3.1f, -14.8f, -1.7f);
    s.ch[1] = reading(-8.9f, -4.6f, -17.2f, -4.4f);
    s.momentary = -12.6;
    s.shortTerm = -15.3;
    s.integrated = -14.9;
    s.range = 6.4;
    s.measuredSeconds = 754.2;
    s.truePeakMaxDb = -0.8f;
    s.correlation = 0.63f;
    s.balanceDb = -1.8f;
    s.stereoSilent = false;
    s.active = true;
    finishMeterReadings(s);
    return s;
}

Snapshot overReadings() {
    Snapshot s = musicReadings();
    s.ch[0] = reading(1.4f, 2.2f, -4.1f, 2.9f, true);
    s.ch[1] = reading(0.02f, 0.03f, -5.0f, 1.2f, true);
    s.momentary = -5.2;
    s.shortTerm = -6.0;
    s.integrated = -7.7;
    s.measuredSeconds = 4000.0;
    s.truePeakMaxDb = 2.2f;
    s.correlation = -0.42f;
    s.balanceDb = 9.5f;
    finishMeterReadings(s);
    return s;
}

Snapshot quietReadings() {
    Snapshot s = musicReadings();
    s.ch[0] = reading(-47.0f, -41.5f, -58.7f, -38.0f);
    s.ch[1] = reading(-51.0f, -44.0f, -61.0f, -60.0f);
    s.momentary = -45.0;
    s.shortTerm = -38.2;
    s.integrated = -0.03;
    s.truePeakMaxDb = 0.04f;
    s.correlation = 0.003f;
    s.balanceDb = 0.02f;
    finishMeterReadings(s);
    return s;
}

Snapshot monoReadings() {
    Snapshot s = musicReadings();
    s.channels = 1;
    s.ch[1] = s.ch[0];
    s.correlation = 1.0f;
    s.balanceDb = 0.0f;
    finishMeterReadings(s);
    return s;
}

std::vector<float> spectrumLevels(size_t count, double at) {
    std::vector<float> out(count);
    for (size_t i = 0; i < count; ++i) {
        const double x = (static_cast<double>(i) + 0.5) / static_cast<double>(count);
        double v = 0.75 - 0.6 * x + 0.12 * std::sin(x * 31 + at) + 0.08 * std::sin(x * 97 + 2 * at);
        v += 0.4 * std::exp(-std::pow((x - 0.35) * 60, 2));
        if (x > 0.9) v = 0;   // nothing up there: the line leaves the floor out
        out[i] = static_cast<float>(std::clamp(v, 0.0, 1.05));
    }
    return out;
}

std::vector<kathos::waveform::Column> waveColumns(kathos::waveform::WaveformEngine& engine, int count, size_t frames) {
    std::vector<kathos::waveform::Column> out;
    std::vector<float> lr(frames * 2);
    uint32_t seed = 1;
    size_t n = 0;
    for (int c = 0; c < count; ++c) {
        for (size_t i = 0; i < frames; ++i, ++n) {
            const double t = static_cast<double>(n) / kSampleRate, beat = std::fmod(t, 1.0);
            seed = seed * 1664525u + 1013904223u;
            const double noise = static_cast<double>(seed >> 8) / (1 << 23) - 1.0;
            const double kick = 0.7 * std::exp(-beat * 9.0) * std::sin(2.0 * kPi * 50.0 * beat);
            const double bass = 0.18 * std::sin(2.0 * kPi * 82.0 * t);
            const double burst = beat > 0.5 ? std::exp(-(beat - 0.5) * 14.0) * noise : 0.0;
            lr[2 * i] = static_cast<float>(std::clamp(kick + bass + 1.6 * burst, -1.0, 1.0));
            lr[2 * i + 1] = static_cast<float>(kick + bass + 0.5 * burst);
        }
        out.push_back(engine.process(lr.data(), frames));
    }
    return out;
}

} // namespace pictures
