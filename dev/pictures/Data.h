//
//  Data.h
//  kathos-pictures
//
//  What the pictures show: made-up sounds and readings, the same in every run.
//  Plain C++.
//

#pragma once

#include <kathos/compass/CompassEngine.h>
#include <kathos/meter/MeterEngine.h>
#include <kathos/tuner/TunerEngine.h>
#include <kathos/waveform/WaveformEngine.h>

#include <cstddef>
#include <memory>
#include <vector>

namespace pictures {

struct CompassNote {
    double midi;        // 60.2: 20 cents over C
    double amplitude;
};
// `seconds` of the notes, each with harmonics, through the engine.
void play(kathos::compass::CompassEngine& engine, const std::vector<CompassNote>& notes, double seconds);

// A note, 0 for silence, going from one offset to another in cents.
struct TunerTone {
    int note;
    double seconds;
    double from, to;
    double vibrato = 0.0;   // cents either way, 5 a second
};
using TunerSound = std::vector<TunerTone>;
std::unique_ptr<kathos::tuner::TunerEngine> play(const TunerSound& sound, bool bassLine = false);
// Held, sliding, shaking and short notes, with a gap.
TunerSound tunerTune();

kathos::meter::Snapshot musicReadings();
// Over full scale, wide out of phase, for more than an hour.
kathos::meter::Snapshot overReadings();
// Quiet, near mono, readings that round to nothing.
kathos::meter::Snapshot quietReadings();
kathos::meter::Snapshot monoReadings();

// A mix-like slope with a few peaks, 0..1; `at` moves it.
std::vector<float> spectrumLevels(size_t count, double at);

// `count` columns of `frames` frames each: a kick every second, a bass, and a
// burst of noise between the kicks that clips on the left.
std::vector<kathos::waveform::Column> waveColumns(kathos::waveform::WaveformEngine& engine, int count, size_t frames);

constexpr double kSampleRate = 48000.0;

} // namespace pictures
