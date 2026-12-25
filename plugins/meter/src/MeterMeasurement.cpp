//
//  MeterMeasurement.cpp
//  kathos-meter
//

#include "MeterMeasurement.h"

#include <kathos/core/AudioRing.h>
#include <kathos/core/DenormalGuard.h>

#include <dispatch/dispatch.h>

#include <algorithm>
#include <chrono>
#include <mutex>
#include <vector>

namespace {
    using Clock = std::chrono::steady_clock;

    // The timer's period. An open editor updates more often.
    constexpr uint64_t kTimerNanoseconds = 50'000'000;
    // An update takes in all the ring holds, in pieces of this many frames.
    // A full ring is about 12 ms of work on an M-series Mac, and only follows
    // a stall of seconds: no need to spread it over several updates.
    constexpr size_t kFramesPerRead = 131072;
    // Longest time one update moves the ballistics on by.
    constexpr double kMaxStep = 0.25;
    // A host hands audio over a buffer at a time, so an update often finds
    // nothing new. Only a gap longer than this (as in Kathos Spectrogram) is a
    // stop: from then on the levels fall as if fed silence.
    constexpr double kStallSeconds = 0.6;
}

struct MeterMeasurement::State {
    explicit State(MeterModule& m) : module(m), reader(m.ring()), lr(kFramesPerRead * 2) {}

    std::mutex mutex;
    bool alive = true;       // false once the measurement is gone: the module is too
    bool running = true;
    MeterModule& module;
    kathos::AudioRingReader reader;
    kathos::meter::MeterEngine engine;
    std::vector<float> lr;   // interleaved L/R, one read
    Clock::time_point lastUpdate{};
    bool updated = false;
    double sinceAudio = kStallSeconds;
    double restDb = 0.0;     // the display shows no level at or below this
    dispatch_source_t timer = nullptr;

    // With the mutex held.
    void update() {
        const kathos::DenormalGuard denormals;   // the timer has none
        const Clock::time_point now = Clock::now();
        const double elapsed = updated ? std::chrono::duration<double>(now - lastUpdate).count() : 0.0;
        lastUpdate = now;
        updated = true;

        const double sampleRate = module.sampleRate();
        const size_t frames = sampleRate > 0 ? readAll(sampleRate) : 0;
        // In an offline render the clock says nothing: blocks come much faster
        // than they play, or seconds apart in a heavy project. The levels move
        // by the length of the audio and stand still between blocks.
        const bool offline = module.plugin().renderingOffline();
        const double dt = offline ? static_cast<double>(frames) / sampleRate : std::clamp(elapsed, 0.0, kMaxStep);
        if (frames > 0) {
            sinceAudio = 0.0;
        } else {
            if (offline) return;
            sinceAudio += elapsed;
            // Everything has fallen back: nothing left to measure or move.
            if (engine.settled(restDb)) return;
            if (sinceAudio > kStallSeconds) engine.idle(dt);
        }
        engine.advance(dt);
    }

    // Run the engine over everything new; returns the number of frames.
    size_t readAll(double sampleRate) {
        const float gain = module.plugin().analysisGain();
        const int channels = static_cast<int>(module.plugin().analysisChannels());
        size_t total = 0;
        reader.readAll(lr.data(), kFramesPerRead, [&](size_t frames, uint64_t skipped) {
            if (skipped > 0) engine.gap();
            if (gain != 1.0f) {
                for (size_t i = 0; i < frames * 2; ++i) lr[i] *= gain;
            }
            engine.process(lr.data(), frames, sampleRate, channels);
            total += frames;
        });
        return total;
    }

    static void tick(void* context) {
        auto* s = static_cast<State*>(context);
        const std::lock_guard<std::mutex> lock(s->mutex);
        if (s->alive && s->running) s->update();
    }

    // The timer is cancelled: nothing refers to the state any more.
    static void finish(void* context) {
        auto* s = static_cast<State*>(context);
        dispatch_release(s->timer);
        delete s;
    }
};

MeterMeasurement::MeterMeasurement(MeterModule& module) : _state(new State(module)) {
    _state->engine.configure(kathos::meter::engineSettings(module.settings()));
    _state->restDb = kathos::meter::displaySettings(module.settings(), true).restDb();
    _state->timer = dispatch_source_create(DISPATCH_SOURCE_TYPE_TIMER, 0, 0, dispatch_get_main_queue());
    if (!_state->timer) return;
    dispatch_set_context(_state->timer, _state);
    dispatch_source_set_event_handler_f(_state->timer, &State::tick);
    dispatch_source_set_cancel_handler_f(_state->timer, &State::finish);
    dispatch_source_set_timer(_state->timer, dispatch_time(DISPATCH_TIME_NOW, static_cast<int64_t>(kTimerNanoseconds)),
                              kTimerNanoseconds, kTimerNanoseconds / 5);
    dispatch_resume(_state->timer);
}

MeterMeasurement::~MeterMeasurement() {
    {
        const std::lock_guard<std::mutex> lock(_state->mutex);
        _state->alive = false;
    }
    // A tick may be on its way: the state goes once the timer has let go.
    if (_state->timer) dispatch_source_cancel(_state->timer);
    else delete _state;
}

void MeterMeasurement::setRunning(bool running) {
    const std::lock_guard<std::mutex> lock(_state->mutex);
    if (running == _state->running) return;
    _state->running = running;
    if (running) {
        // Continue at "now".
        _state->reader.skipToNow();
        _state->engine.gap();
        _state->updated = false;
    }
}

void MeterMeasurement::settingsChanged() {
    const std::lock_guard<std::mutex> lock(_state->mutex);
    _state->engine.configure(kathos::meter::engineSettings(_state->module.settings()));
    _state->restDb = kathos::meter::displaySettings(_state->module.settings(), true).restDb();
}

void MeterMeasurement::update() {
    const std::lock_guard<std::mutex> lock(_state->mutex);
    if (_state->running) _state->update();
}

kathos::meter::Snapshot MeterMeasurement::snapshot() const {
    const std::lock_guard<std::mutex> lock(_state->mutex);
    return _state->engine.snapshot();
}

bool MeterMeasurement::settled() const {
    const std::lock_guard<std::mutex> lock(_state->mutex);
    return _state->engine.settled(_state->restDb);
}

void MeterMeasurement::resetPeaks() {
    const std::lock_guard<std::mutex> lock(_state->mutex);
    _state->engine.resetPeaks();
}

void MeterMeasurement::resetLoudness() {
    const std::lock_guard<std::mutex> lock(_state->mutex);
    _state->engine.resetLoudness();
}
