//
//  AudioRingTests.cpp
//  kathos-core-tests
//

#include <doctest/doctest.h>
#include <kathos/core/AudioRing.h>

#include <atomic>
#include <chrono>
#include <cstdint>
#include <random>
#include <stdexcept>
#include <thread>
#include <vector>

using kathos::AudioRing;
using kathos::AudioRingReader;

namespace {

// Ramp values stay exact in a float up to 2^24; wrap well below that.
constexpr uint64_t kRampWrap = uint64_t{1} << 20;
float rampAt(uint64_t pos) { return static_cast<float>(pos % kRampWrap); }

// Writes `frames` stereo frames continuing the ramp: left = ramp, right = -ramp.
struct RampWriter {
    uint64_t pos = 0;
    std::vector<float> left, right;

    void write(AudioRing& ring, uint32_t frames) {
        left.resize(frames);
        right.resize(frames);
        for (uint32_t i = 0; i < frames; ++i) {
            left[i] = rampAt(pos + i);
            right[i] = -rampAt(pos + i);
        }
        const float* data[] = {left.data(), right.data()};
        ring.write(data, 2, frames);
        pos += frames;
    }
};

// Checks that `frames` interleaved stereo frames are the ramp from `firstPos`.
bool isRamp(const float* out, size_t frames, uint64_t firstPos) {
    for (size_t i = 0; i < frames; ++i) {
        if (out[2 * i] != rampAt(firstPos + i) || out[2 * i + 1] != -rampAt(firstPos + i)) return false;
    }
    return true;
}

} // namespace

TEST_CASE("capacity is a power of two and channels are clamped") {
    CHECK(AudioRing(2, 1000).capacity() == 1024);
    CHECK(AudioRing(2, 1024).capacity() == 1024);
    CHECK(AudioRing(2, 0).capacity() == 1);
    CHECK(AudioRing(0, 16).channels() == 1);
    CHECK(AudioRing(5, 16).channels() == 2);
}

TEST_CASE("planar input comes out interleaved") {
    AudioRing ring(2, 16);
    AudioRingReader reader(ring);
    const float l[] = {1, 2, 3};
    const float r[] = {-1, -2, -3};
    const float* data[] = {l, r};
    ring.write(data, 2, 3);

    float out[32] = {};
    const auto res = reader.readNew(out, 16);
    REQUIRE(res.frames == 3);
    CHECK(res.skipped == 0);
    const float expected[] = {1, -1, 2, -2, 3, -3};
    for (int i = 0; i < 6; ++i) CHECK(out[i] == expected[i]);
}

TEST_CASE("channel count mismatches") {
    AudioRing ring(2, 16);
    AudioRingReader reader(ring);
    float out[32] = {};

    SUBCASE("mono input feeds both sides") {
        const float m[] = {0.5f, -0.25f};
        const float* data[] = {m};
        ring.write(data, 1, 2);
        REQUIRE(reader.readNew(out, 16).frames == 2);
        CHECK(out[0] == 0.5f);
        CHECK(out[1] == 0.5f);
        CHECK(out[2] == -0.25f);
        CHECK(out[3] == -0.25f);
    }
    SUBCASE("extra input channels are ignored") {
        const float a[] = {1}, b[] = {2}, c[] = {3};
        const float* data[] = {a, b, c};
        ring.write(data, 3, 1);
        REQUIRE(reader.readNew(out, 16).frames == 1);
        CHECK(out[0] == 1);
        CHECK(out[1] == 2);
    }
    SUBCASE("no input writes silence") {
        out[0] = out[1] = 9;
        ring.write(nullptr, 0, 4);
        REQUIRE(reader.readNew(out, 16).frames == 4);
        for (int i = 0; i < 8; ++i) CHECK(out[i] == 0.0f);
    }
    SUBCASE("mono ring keeps the first input channel") {
        AudioRing mono(1, 16);
        AudioRingReader monoReader(mono);
        const float l[] = {7}, r[] = {8};
        const float* data[] = {l, r};
        mono.write(data, 2, 1);
        REQUIRE(monoReader.readNew(out, 16).frames == 1);
        CHECK(out[0] == 7);
    }
}

TEST_CASE("variable block sizes and wraparound arrive in order") {
    AudioRing ring(2, 64);
    AudioRingReader reader(ring);
    RampWriter writer;
    std::vector<float> out(2 * 64);
    uint64_t readPos = 0;

    for (uint32_t block : {1u, 7u, 0u, 63u, 64u, 5u, 33u, 17u, 64u, 2u}) {
        writer.write(ring, block);
        const auto res = reader.readNew(out.data(), 64);
        CHECK(res.frames == block);
        CHECK(res.skipped == 0);
        CHECK(isRamp(out.data(), res.frames, readPos));
        readPos += res.frames;
    }
    CHECK(ring.readEnd() == readPos);
}

TEST_CASE("readNew keeps the most recent frames when more arrived than fit") {
    AudioRing ring(2, 64);
    AudioRingReader reader(ring);
    RampWriter writer;
    writer.write(ring, 50);

    std::vector<float> out(2 * 20);
    const auto res = reader.readNew(out.data(), 20);
    CHECK(res.frames == 20);
    CHECK(res.skipped == 30);
    CHECK(isRamp(out.data(), 20, 30));

    // Nothing new: nothing returned.
    CHECK(reader.readNew(out.data(), 20).frames == 0);
}

TEST_CASE("a reader that fell behind gets the last capacity frames") {
    AudioRing ring(2, 16);
    AudioRingReader reader(ring);
    RampWriter writer;
    for (int i = 0; i < 4; ++i) writer.write(ring, 10);   // 40 frames into 16 slots

    std::vector<float> out(2 * 64);
    const auto res = reader.readNew(out.data(), 64);
    CHECK(res.frames == 16);
    CHECK(res.skipped == 24);
    CHECK(isRamp(out.data(), 16, 24));
}

TEST_CASE("readNext takes the oldest frames and leaves the rest") {
    AudioRing ring(2, 64);
    AudioRingReader reader(ring);
    RampWriter writer;
    std::vector<float> out(2 * 64);
    writer.write(ring, 50);

    auto res = reader.readNext(out.data(), 20);
    CHECK(res.frames == 20);
    CHECK(res.skipped == 0);
    CHECK(isRamp(out.data(), 20, 0));

    // 100 written, 20 read: frames 20 to 35 are overwritten.
    writer.write(ring, 50);
    res = reader.readNext(out.data(), 20);
    CHECK(res.frames == 20);
    CHECK(res.skipped == 16);
    CHECK(isRamp(out.data(), 20, 36));

    res = reader.readNext(out.data(), 64);
    CHECK(res.frames == 44);
    CHECK(res.skipped == 0);
    CHECK(isRamp(out.data(), 44, 56));
    CHECK(reader.readNext(out.data(), 64).frames == 0);
}

TEST_CASE("readAll hands out everything the ring holds, piece by piece") {
    AudioRing ring(2, 64);
    AudioRingReader reader(ring);
    RampWriter writer;
    std::vector<float> out(2 * 10);
    uint64_t pos = 0, skippedTotal = 0;
    bool ok = true;
    const auto readAll = [&] {
        reader.readAll(out.data(), 10, [&](size_t frames, uint64_t skipped) {
            pos += skipped;
            skippedTotal += skipped;
            ok = ok && frames <= 10 && isRamp(out.data(), frames, pos);
            pos += frames;
        });
    };
    writer.write(ring, 64);
    readAll();
    CHECK(ok);
    CHECK(pos == 64);
    CHECK(skippedTotal == 0);

    writer.write(ring, 100);
    readAll();
    CHECK(ok);
    CHECK(pos == 164);
    CHECK(skippedTotal == 36);

    readAll();
    CHECK(pos == 164);
}

TEST_CASE("a single block larger than the capacity keeps its tail") {
    AudioRing ring(2, 16);
    AudioRingReader reader(ring);
    RampWriter writer;
    writer.write(ring, 40);
    CHECK(ring.readEnd() == 40);

    std::vector<float> out(2 * 64);
    const auto res = reader.readNew(out.data(), 64);
    CHECK(res.frames == 16);
    CHECK(isRamp(out.data(), 16, 24));
}

TEST_CASE("copy flags frames that were overwritten") {
    AudioRing ring(2, 16);
    RampWriter writer;
    writer.write(ring, 40);   // intact: 24..39

    std::vector<float> out(2 * 8, 9.0f);
    const uint64_t intact = ring.copy(20, 8, out.data());
    CHECK(intact == 24);
    for (int i = 0; i < 8; ++i) CHECK(out[i] == 0.0f);   // frames 20..23 zeroed
    CHECK(isRamp(out.data() + 8, 4, 24));
}

TEST_CASE("latest returns the newest frames without consuming them") {
    AudioRing ring(2, 64);
    AudioRingReader reader(ring);
    RampWriter writer;
    std::vector<float> out(2 * 32, 9.0f);

    SUBCASE("zero-padded at the front before enough audio arrived") {
        writer.write(ring, 10);
        CHECK(ring.latest(out.data(), 32) == 10);
        for (int i = 0; i < 2 * 22; ++i) CHECK(out[i] == 0.0f);
        CHECK(isRamp(out.data() + 2 * 22, 10, 0));
    }
    SUBCASE("exactly the newest frames once there are enough") {
        writer.write(ring, 100);
        CHECK(ring.latest(out.data(), 32) == 32);
        CHECK(isRamp(out.data(), 32, 68));
    }
    SUBCASE("the reader cursor is unaffected") {
        writer.write(ring, 10);
        ring.latest(out.data(), 32);
        CHECK(reader.readNew(out.data(), 32).frames == 10);
    }
    SUBCASE("more than the capacity is clamped") {
        AudioRing small(2, 8);
        RampWriter w;
        w.write(small, 20);
        std::vector<float> big(2 * 12, 9.0f);
        CHECK(small.latest(big.data(), 12) == 8);
        for (int i = 0; i < 8; ++i) CHECK(big[i] == 0.0f);
        CHECK(isRamp(big.data() + 8, 8, 12));
    }
}

TEST_CASE("a reader only sees frames written after it was created") {
    AudioRing ring(2, 64);
    RampWriter writer;
    writer.write(ring, 10);

    AudioRingReader reader(ring);
    std::vector<float> out(2 * 64);
    CHECK(reader.readNew(out.data(), 64).frames == 0);

    writer.write(ring, 5);
    const auto res = reader.readNew(out.data(), 64);
    CHECK(res.frames == 5);
    CHECK(isRamp(out.data(), 5, 10));

    writer.write(ring, 7);
    reader.skipToNow();
    CHECK(reader.readNew(out.data(), 64).frames == 0);
}

// The writer runs in its own thread with random block sizes; the reader
// checks that everything it gets is an intact, gap-accounted ramp. The ring
// is small so the reader regularly falls behind and overwrites happen during
// copies. The writer goes on past kTotalFrames until the reader has made
// kMinChecks of each kind, so a slow or busy machine (a CI runner) only makes
// the test longer; kMaxTime bounds it if the reader never gets there.
// Run under ThreadSanitizer via the `tsan` preset.
TEST_CASE("concurrent writer and reader never see torn or misplaced frames") {
    AudioRing ring(2, 1024);
    AudioRingReader reader(ring);
    std::atomic<bool> done{false};
    std::atomic<bool> enoughChecks{false};
    constexpr uint64_t kTotalFrames = 4'000'000;
    constexpr auto kMaxTime = std::chrono::seconds(10);
    constexpr uint64_t kMinChecks = 100;

    std::thread writerThread([&] {
        const auto deadline = std::chrono::steady_clock::now() + kMaxTime;
        RampWriter writer;
        writer.left.reserve(512);
        writer.right.reserve(512);
        std::mt19937 rng(1);
        std::uniform_int_distribution<uint32_t> block(1, 512);
        while (writer.pos < kTotalFrames ||
               (!enoughChecks.load(std::memory_order_acquire) && std::chrono::steady_clock::now() < deadline)) {
            writer.write(ring, block(rng));
            if (rng() % 64 == 0) std::this_thread::yield();
        }
        done.store(true, std::memory_order_release);
    });

    std::vector<float> out(2 * 2048);
    uint64_t expectedNext = 0;
    uint64_t reads = 0, skippedTotal = 0, latestChecks = 0;
    bool ok = true;
    std::mt19937 rng(2);

    while (ok) {
        const bool finished = done.load(std::memory_order_acquire);

        const auto res = reader.readNew(out.data(), 1 + rng() % 1024);
        expectedNext += res.skipped;
        if (!isRamp(out.data(), res.frames, expectedNext)) ok = false;
        expectedNext += res.frames;
        skippedTotal += res.skipped;
        ++reads;

        // The other way to read: in order, a piece at a time.
        reader.readAll(out.data(), 1 + rng() % 256, [&](size_t frames, uint64_t skipped) {
            expectedNext += skipped;
            if (!isRamp(out.data(), frames, expectedNext)) ok = false;
            expectedNext += frames;
            skippedTotal += skipped;
        });

        const size_t want = 1 + rng() % 2048;
        const size_t got = ring.latest(out.data(), want);
        if (got > 0) {
            // The intact frames sit at the end and must be consecutive.
            const float* tail = out.data() + 2 * (want - got);
            const uint64_t first = static_cast<uint64_t>(tail[0]);
            if (!isRamp(tail, got, first)) ok = false;
            ++latestChecks;
        }
        if (reads >= kMinChecks && latestChecks >= kMinChecks) enoughChecks.store(true, std::memory_order_release);

        if (finished) break;
        if (rng() % 16 == 0) std::this_thread::sleep_for(std::chrono::microseconds(rng() % 200));
    }
    writerThread.join();

    // Drain whatever arrived after the last read.
    const auto res = reader.readNew(out.data(), 1024);
    expectedNext += res.skipped;
    CHECK(isRamp(out.data(), res.frames, expectedNext));
    expectedNext += res.frames;

    CHECK(ok);
    CHECK(expectedNext == ring.readEnd());
    CHECK(reads >= kMinChecks);
    CHECK(latestChecks >= kMinChecks);
    MESSAGE("reads: " << reads << ", frames skipped: " << skippedTotal);
}

TEST_CASE("the read delay holds the readers back") {
    AudioRing ring(2, 64);
    RampWriter writer;
    float out[128] = {};

    SUBCASE("nothing is readable until the delay has passed") {
        ring.setReadDelay(10);
        AudioRingReader reader(ring);
        writer.write(ring, 8);
        CHECK(ring.readEnd() == 0);
        CHECK(reader.readNew(out, 64).frames == 0);
        writer.write(ring, 8);
        const auto r = reader.readNew(out, 64);
        CHECK(r.frames == 6);
        CHECK(r.skipped == 0);
        CHECK(isRamp(out, 6, 0));
    }
    SUBCASE("latest() ends where the readers do") {
        ring.setReadDelay(4);
        writer.write(ring, 20);
        REQUIRE(ring.latest(out, 8) == 8);
        CHECK(isRamp(out, 8, 8));
    }
    SUBCASE("a longer delay repeats nothing") {
        AudioRingReader newest(ring), all(ring);
        writer.write(ring, 20);
        CHECK(newest.readNew(out, 64).frames == 20);
        CHECK(all.readNext(out, 64).frames == 20);
        ring.setReadDelay(10);
        writer.write(ring, 6);
        CHECK(newest.readNew(out, 64).frames == 0);
        CHECK(all.readNext(out, 64).frames == 0);
        int pieces = 0;
        all.readAll(out, 64, [&](size_t, uint64_t) { ++pieces; });
        CHECK(pieces == 0);
        writer.write(ring, 7);
        auto r = newest.readNew(out, 64);
        REQUIRE(r.frames == 3);
        CHECK(r.skipped == 0);
        CHECK(isRamp(out, 3, 20));
        r = all.readNext(out, 64);
        REQUIRE(r.frames == 3);
        CHECK(r.skipped == 0);
        CHECK(isRamp(out, 3, 20));
    }
    SUBCASE("a delay that grows while everything is read") {
        // No audio comes after it, as when a host stops: it must return.
        AudioRingReader reader(ring);
        writer.write(ring, 20);
        int pieces = 0;
        size_t frames = 0;
        const auto take = [&](size_t n, uint64_t) {
            ring.setReadDelay(16);
            frames += n;
            if (++pieces > 100) throw std::runtime_error("reads on for ever");
        };
        CHECK_NOTHROW(reader.readAll(out, 8, take));
        CHECK(pieces == 1);
        CHECK(frames == 8);
        // The rest comes once the audio has caught up.
        writer.write(ring, 16);
        CHECK(reader.readNext(out, 64).frames == 12);
        CHECK(isRamp(out, 12, 8));
    }
    SUBCASE("a shorter delay moves the readers on") {
        ring.setReadDelay(16);
        AudioRingReader reader(ring);
        writer.write(ring, 20);
        CHECK(reader.readNew(out, 64).frames == 4);
        ring.setReadDelay(0);
        const auto r = reader.readNew(out, 64);
        REQUIRE(r.frames == 16);
        CHECK(isRamp(out, 16, 4));
    }
    SUBCASE("at most half the capacity") {
        CHECK(ring.setReadDelay(20) == 20);
        CHECK(ring.setReadDelay(1000) == 32);
        writer.write(ring, 64);
        CHECK(ring.readEnd() == 32);
    }
}
