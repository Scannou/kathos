//
//  ColumnPacer.h
//  kathos-core
//
//  When a scrolling picture gets its columns (Kathos Spectrogram, Kathos
//  Waveform): runs a SpectrogramClock on the audio readable from the ring, holds
//  the picture while the host sends none, and names each column that is due by
//  the place in the audio it stands for, once.
//

#pragma once

#include "kathos/spectrogram/SpectrogramClock.h"

#include <cmath>
#include <cstdint>

namespace kathos::spectrogram {

class ColumnPacer {
public:
    // No new audio for this long means the host stopped processing: the picture
    // holds. Longer than any host buffer the clock follows.
    static constexpr double kStallSeconds = 0.6;
    // A display frame later than this says nothing about the host's buffer length.
    static constexpr double kLateFrameSeconds = 0.1;

    enum class State {
        Runs,
        Stops,   // the first frame at rest
        Rests,
    };

    // `written`: the frames readable from the ring so far.
    explicit ColumnPacer(uint64_t written) : _written(written) {}

    // Continue at "now" rather than with what was missed.
    void restart() { _clock.reset(); }

    // Once per display frame, at host time `now`. The picture rests while
    // `held`, and while no audio comes.
    State frame(double now, uint64_t written, double sampleRate, bool held) {
        const bool onTime = _lastFrame > 0 && now - _lastFrame < kLateFrameSeconds;
        _lastFrame = now;
        // The read delay has grown: start over there. The columns already drawn
        // are not drawn again.
        if (written < _written) {
            _clock.reset();
            _written = written;
            _lastAudio = now;
        }
        if (written != _written) {
            // Audio arrives one host buffer at a time; the clock keeps the
            // columns far enough behind for theirs to be there.
            if (onTime && sampleRate > 0) _clock.noteStreamStep(static_cast<double>(written - _written) / sampleRate);
            _written = written;
            _lastAudio = now;
        }
        if (held || sampleRate <= 0 || now - _lastAudio > kStallSeconds) {
            _clock.reset();
            const bool rested = _resting;
            _resting = true;
            return rested ? State::Rests : State::Stops;
        }
        _now = now;
        _sampleRate = sampleRate;
        _resting = false;
        return State::Runs;
    }

    // While it runs: calls draw(end) for each column due, `hop` seconds apart.
    // Its audio ends before frame `end` of the stream.
    template <class Draw>
    void columns(double hop, Draw&& draw) {
        const int due = _clock.due(_now, true, static_cast<double>(_written) / _sampleRate, hop);
        for (int i = 0; i < due; ++i) {
            const auto end = static_cast<int64_t>(std::llround(_clock.next(hop) * _sampleRate));
            // The audio is not there yet; pick up next frame.
            if (end > static_cast<int64_t>(_written)) break;
            // A restarted clock steps back a little: columns already drawn (and
            // those before the stream began) are not drawn again.
            if (end > _drawnEnd) {
                draw(end);
                _drawnEnd = end;
            }
            _clock.advance(hop);
        }
    }

    // How far time has moved past the newest column, in columns (0..1).
    double phase(double hop) const { return _clock.phase(hop); }

private:
    SpectrogramClock _clock;
    uint64_t _written;
    int64_t _drawnEnd = 0;       // where the newest column's audio ends
    double _lastFrame = 0.0;
    double _lastAudio = 0.0;     // the last frame that found new audio
    double _now = 0.0;
    double _sampleRate = 0.0;
    bool _resting = false;
};

} // namespace kathos::spectrogram
