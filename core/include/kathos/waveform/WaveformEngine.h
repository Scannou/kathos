//
//  WaveformEngine.h
//  kathos-core
//
//  Kathos Waveform's analysis: turns the audio of one column of the picture into
//  what is drawn there, per lane (left and right, mid and side, or one signal):
//  the lowest and highest sample of the last moment, the RMS level around it,
//  how loud the lows, mids and highs are, and whether it reached full scale.
//  Plain C++.
//

#pragma once

#include "kathos/core/SongTimeline.h"
#include "kathos/scope/StereoAnalysis.h"

#include <cstddef>
#include <deque>
#include <vector>

namespace kathos::waveform {

// Which signals are drawn, one lane each.
enum Channels {
    ChannelsLeftRight = 0,
    ChannelsMidSide = 1,    // (L + R) / 2 over (L - R) / 2
    ChannelsMid = 2,
    ChannelsLeft = 3,
    ChannelsRight = 4,
    ChannelsSide = 5,
};

constexpr int kMaxLanes = 2;
inline int laneCount(int channels) { return channels == ChannelsLeftRight || channels == ChannelsMidSide ? 2 : 1; }

enum Band { BandLow = 0, BandMid = 1, BandHigh = 2, kBandCount = 3 };

struct Lane {
    // The samples lie between these. A column of a bass note holds only a part of
    // a period, and next to each other such parts are a comb that flickers as it
    // scrolls. So each band reaches as far as in the last periods of its lowest
    // frequency: the bass is held, a hi-hat over it is as short as it is. Never
    // beyond what the samples of the last kHoldSeconds reached. The last sample of
    // the column before counts too, so that the columns of a slow wave join.
    float min = 0.0f, max = 0.0f;
    float rms = 0.0f;                  // each band over a little longer than it is held
    float bands[kBandCount] = {};      // power, the most while held; rises at once, falls smoothly
    // How far each band reaches by itself, held as above.
    float bandMin[kBandCount] = {}, bandMax[kBandCount] = {};
    bool overHigh = false, overLow = false;   // reached full scale, upwards or downwards
};

struct Column {
    Lane lanes[kMaxLanes];
    BeatLines::Line line;   // of the song, which the engine does not know
};

struct EngineSettings {
    int channels = ChannelsLeftRight;
    double lowHz = 200.0;     // low / mid crossover
    double highHz = 2000.0;   // mid / high crossover
};

class WaveformEngine {
public:
    // Full scale is reached with this many samples in a row, as Kathos Meter's
    // clip light has it: a peak normalised to full scale is not a clip.
    static constexpr int kFullScaleRun = 3;
    static constexpr float kFullScale = 0.99999f;
    // A period of 40 Hz: how long the lows are held. The mids and highs are held
    // for two periods of the crossover below them: with one, notes that beat
    // against each other within a band still ripple.
    static constexpr double kHoldSeconds = 0.025;
    static constexpr double kHoldPeriods = 2.0;

    // Starts over when anything changes.
    void configure(const EngineSettings& settings, double sampleRate);
    // Forget the audio so far: what comes next does not follow it.
    void reset();

    double sampleRate() const { return _sampleRate; }

    // The column of these interleaved L/R frames, which follow those of the
    // call before.
    Column process(const float* lr, size_t frames);

private:
    // What one column holds by itself.
    struct Part {
        float min = 0.0f, max = 0.0f;
        float bandMin[kBandCount] = {}, bandMax[kBandCount] = {};
        double bands[kBandCount] = {};
        double seconds = 0.0;
    };

    struct State {
        std::deque<Part> parts;   // the columns of the last kHoldSeconds, the newest last
        float last = 0.0f;        // the last sample
        double power = 0.0;       // smoothed over kHoldSeconds, for the RMS level
        double slow[kBandCount] = {}, fast[kBandCount] = {};   // of each band: as long, and as it is held
        double bands[kBandCount] = {};
        int highRun = 0, lowRun = 0;   // samples in a row at full scale
    };

    void laneSignals(const float* lr, size_t frames);

    EngineSettings _settings;
    double _sampleRate = 0.0;
    double _hold[kBandCount] = {};   // seconds
    stereo::ThreeBandSplitter _splitter;
    State _states[kMaxLanes];
    bool _started = false;                    // there is a last sample
    std::vector<float> _signals;              // the lanes' samples, interleaved
    std::vector<float> _bandSignals[kBandCount];
};

} // namespace kathos::waveform
