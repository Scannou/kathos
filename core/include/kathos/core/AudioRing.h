//
//  AudioRing.h
//  kathos-core
//
//  Lock-free single-producer / single-consumer audio history, carrying
//  samples from the audio thread to the UI. The writer never waits: when the
//  reader falls behind, the oldest frames are overwritten. Positions are
//  absolute frame counts since construction (64-bit; they do not wrap in
//  practice).
//
//  Every copy is validated against the writer's claim counter (seqlock
//  style), so frames overwritten while the reader copied them are reported
//  as lost instead of returned torn.
//
//  Readers can be held back by a delay, so that the displays show the audio
//  when it is heard rather than when it was processed (setReadDelay).
//
//  Frames are stored interleaved. The reader side hands out interleaved
//  frames too, the layout the scope, the spectrum and the spectrogram consume.
//

#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <memory>

namespace kathos {

class AudioRing {
public:
    static constexpr uint32_t kMaxChannels = 2;

    // Allocates; call off the audio thread. `channels` is clamped to 1..2,
    // the capacity rounded up to a power of two.
    AudioRing(uint32_t channels, size_t minCapacityFrames);
    AudioRing(const AudioRing&) = delete;
    AudioRing& operator=(const AudioRing&) = delete;

    uint32_t channels() const { return _channels; }
    size_t capacity() const { return _capacity; }

    // --- Writer (one thread, realtime safe) ---

    // Append `frames` frames from planar `data` with `channelCount`
    // channels. With fewer input channels than the ring has, the last one
    // is repeated (mono feeds both sides); extra ones are ignored. No input
    // (zero channels or null data) appends silence.
    void write(const float* const* data, uint32_t channelCount, uint32_t frames);

    // The frame the next block begins at.
    uint64_t written() const { return _written.load(std::memory_order_relaxed); }

    // Readers get the audio this many frames late; at most half the capacity,
    // so that as much history stays readable. A longer delay than before holds
    // them until the audio has caught up, a shorter one moves them on. Returns
    // the delay they have.
    uint64_t setReadDelay(uint64_t frames) {
        const uint64_t delay = frames < _capacity / 2 ? frames : _capacity / 2;
        _delay.store(delay, std::memory_order_relaxed);
        return delay;
    }

    // --- Reader (one thread) ---

    // Frames written so far, less the read delay; everything before this
    // position is readable until it is overwritten. It steps back when the
    // delay grows.
    uint64_t readEnd() const {
        const uint64_t written = _written.load(std::memory_order_acquire);
        const uint64_t delay = _delay.load(std::memory_order_relaxed);
        return written > delay ? written - delay : 0;
    }

    // Copy frames [from, from + frames) into `out` (frames * channels()
    // floats). Every frame must be below readEnd(). Returns the first
    // position whose frame is intact: frames before it had already been
    // overwritten and are zeroed in `out`.
    uint64_t copy(uint64_t from, size_t frames, float* out) const;

    // The most recent `frames` frames, oldest first, into `out`. When fewer
    // are available the front is zero-filled. Returns how many frames came
    // from the ring.
    size_t latest(float* out, size_t frames) const;

private:
    uint32_t _channels;
    size_t _capacity;
    uint64_t _mask;
    std::unique_ptr<std::atomic<float>[]> _samples;

    // Written by the writer only. _claimed moves first (before any sample of
    // a block is stored), _written last (once the block is complete).
    alignas(64) std::atomic<uint64_t> _claimed{0};
    std::atomic<uint64_t> _written{0};
    std::atomic<uint64_t> _delay{0};

    static_assert(std::atomic<uint64_t>::is_always_lock_free);
    static_assert(std::atomic<float>::is_always_lock_free);
};

// Reader cursor for consuming every new frame once (the scope's pattern).
class AudioRingReader {
public:
    // Starts at the ring's current end: only frames that become readable from
    // now on are read.
    explicit AudioRingReader(const AudioRing& ring);

    struct Result {
        size_t frames = 0;     // frames written to `out`
        uint64_t skipped = 0;  // new frames not returned (over maxFrames, or overwritten)
    };

    // The frames readable since the previous call, oldest first, at most
    // `maxFrames` of them: when more arrived, the most recent are kept and
    // the rest skipped. `out` holds maxFrames * channels floats.
    Result readNew(float* out, size_t maxFrames);

    // For a reader that must not miss any frame: the oldest ones first, at
    // most `maxFrames` of them, and what did not fit stays for the next call.
    // Only frames the ring no longer holds are skipped; they lie before those
    // returned.
    Result readNext(float* out, size_t maxFrames);

    // Everything the ring holds, in pieces of at most `maxFrames` (over 0)
    // frames: calls take(frames, skipped) after each piece is in `out`, with
    // the number of frames lost right before it.
    template <class Take>
    void readAll(float* out, size_t maxFrames, Take&& take) {
        // Up to where the writer is now: a fast one is not chased.
        const uint64_t end = _ring.readEnd();
        while (_cursor < end) {
            const Result r = readNext(out, maxFrames);
            // The read delay has grown meanwhile: the rest is for a later call.
            if (r.frames == 0 && r.skipped == 0) return;
            take(r.frames, r.skipped);
        }
    }

    // Forget everything readable so far (e.g. after the view was hidden).
    void skipToNow() { _cursor = _ring.readEnd(); }

private:
    // Move on to `from` + `frames`, handing out the frames from `from` on.
    Result read(uint64_t from, size_t frames, float* out);

    const AudioRing& _ring;
    uint64_t _cursor;
};

} // namespace kathos
