//
//  MeterEngine.h
//  kathos-core (ported from foo_jl_levelmeter_mac)
//
//  Runs every detector over the audio it is given and turns the
//  results into one display snapshot per frame: bar ballistics (instant
//  attack, timed fall, peak hold), session maxima, clip latches, needle
//  readings, loudness and stereo figures. Pure C++, no SDK.
//

#pragma once

#include "kathos/meter/Detectors.h"
#include "kathos/meter/Loudness.h"
#include "kathos/meter/StereoStats.h"
#include "kathos/meter/TruePeak.h"

#include <cstddef>
#include <vector>

namespace kathos::meter {

struct EngineSettings {
    double rmsWindowSeconds = 0.3;
    bool   rmsSineReadsPeak = false;     // +3 dB so a sine's RMS equals its peak
    double peakFallDbPerSecond = 11.8;   // 20 dB in 1.7 s
    double peakHoldSeconds = 1.5;        // 0 = no hold marker
    bool   peakHoldForever = false;      // hold until reset
    bool   truePeak = true;              // bars and maxima use inter-sample peaks
    NeedleBallistics needle = NeedleBallistics::VU;
    double referenceDbfs = -18.0;        // sine RMS level that reads 0 on the needle
    double correlationSeconds = 0.3;
    double clipDbfs = 0.0;               // peaks above this latch the clip light
    // With more than 1: the clip light needs this many samples in a row at
    // full scale (the usual test for a real clip: 3) instead of one peak.
    int    overSamples = 1;
};

struct ChannelReading {
    float peakDb = kFloorDb;   // bar peak, with fall
    float holdDb = kFloorDb;   // held peak marker
    float rmsDb = kFloorDb;
    float maxDb = kFloorDb;    // highest peak since reset
    bool  clip = false;        // latched until reset
    float needleDb = kFloorDb; // needle reading relative to the reference (VU)

    bool operator==(const ChannelReading&) const = default;
};

struct Snapshot {
    int channels = 2;                 // 1 = mono source (both readings equal)
    ChannelReading ch[2];
    double momentary;                 // LUFS, -inf before any audio
    double shortTerm;
    double integrated;
    double range = 0;                 // LU
    double measuredSeconds = 0;
    float truePeakMaxDb = kFloorDb;   // max of both channels over the loudness measurement
    float psrDb = 0;                  // recent peak (3 s) minus short-term
    bool psrValid = false;
    LoudnessHistory history;           // fixed 60 s ring; no dynamic allocation
    float correlation = 0;
    float balanceDb = 0;
    bool  stereoSilent = true;
    bool  active = false;             // audio arrived in the last frame
    Snapshot();

    bool operator==(const Snapshot&) const = default;
};

// Peak-to-short-term difference in LU. The peak is in dBFS; invalid inputs
// produce the meter's floor value. Kept pure so the calculation is testable.
float psrDifferenceDb(float peakDb, double shortTerm);

class MeterEngine {
public:
    MeterEngine();

    void configure(const EngineSettings &s);
    const EngineSettings &settings() const { return _settings; }

    // Interleaved stereo frames; `channels` is the source's count (1 = mono,
    // in which case both values of each frame are the same).
    void process(const float *lr, size_t frames, double sampleRate, int channels);

    // Frames were lost between the last process() and the next one. Nothing is
    // measured across the gap; every measurement goes on after it.
    void gap();

    // No audio for `dt` seconds (paused, stopped): levels fall as if fed
    // silence, but the integrated loudness keeps its value.
    void idle(double dt);

    // Apply display ballistics over `dt` seconds and publish the snapshot.
    void advance(double dt);

    // No audio in the last frame, the needle, loudness and stereo readings
    // are at rest, and the bars have fallen to `restDb`, below which nothing
    // shows (DisplaySettings::restDb()). Until audio arrives again, idle()
    // and advance() change nothing that shows.
    bool settled(double restDb) const;

    const Snapshot &snapshot() const { return _snap; }

    // Clear held maxima and clip lights (click on the meter).
    void resetPeaks();
    // Start a new loudness measurement (track change, or on request),
    // including the true peak max that goes with it.
    void resetLoudness();

private:
    void setSampleRate(double sr);
    void runDetectors(const float *lr, size_t frames);
    void notePsrPeak(float peak, size_t frames);
    // The RMS, needle, stereo and loudness readings are at rest.
    bool detectorsSettled() const;
    // `lr`, or a copy with broken samples silenced when it has any.
    const float *cleanSamples(const float *lr, size_t frames);

    EngineSettings _settings;
    double _sampleRate = 0;
    int _channels = 2;

    RmsWindow _rms[2];
    VuBallistics _vu[2];
    QuasiPeak _ppm[2];
    TruePeakDetector _tp[2];
    StereoStats _stereo;
    LoudnessMeter _loudness;

    // Peaks since the last advance()
    float _blockSample[2] = {0, 0};
    float _blockTrue[2] = {0, 0};
    int   _fullScaleRun[2] = {0, 0};   // samples in a row at full scale, across blocks
    bool  _overSeen[2] = {false, false};   // a long enough run since the last advance()
    bool  _gotAudio = false;
    bool  _stalled = true;              // idle()/gap(): freeze the history endpoint
    double _holdTimer[2] = {0, 0};
    float _measurementPeakDb = kFloorDb;   // reset with the loudness measurement

    // Highest true (or sample) peak per 100 ms slot over the last 3 s.
    static constexpr int kPsrSlots = 30;
    float _psrSlot[kPsrSlots];
    int _psrPos = 0;
    size_t _psrFill = 0;

    std::vector<float> _silence;
    std::vector<float> _clean;
    Snapshot _snap;
};

} // namespace kathos::meter
