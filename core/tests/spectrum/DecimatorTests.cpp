//
//  DecimatorTests.cpp
//  kathos-core-tests
//

#include <kathos/spectrum/Decimator.h>

#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <vector>

using namespace kathos::spectrum;

namespace {

constexpr double kTwoPi = 6.283185307179586476925286766559;

// The left channel of what comes out.
std::vector<float> decimated(Decimator& d, const std::vector<float>& lr, size_t block) {
    std::vector<float> out;
    for (size_t at = 0; at < lr.size() / 2; at += block) {
        d.feed(lr.data() + 2 * at, std::min(block, lr.size() / 2 - at), [&](const float* mid, size_t n) {
            for (size_t i = 0; i < n; ++i) {
                REQUIRE(mid[2 * i] == mid[2 * i + 1]);
                out.push_back(mid[2 * i]);
            }
        });
    }
    return out;
}

// How much of a full-scale sine comes through, dB: the RMS of 4000 samples
// once settled, whole cycles of the tones below.
double gainDb(size_t factor, double hz, double rate) {
    Decimator d;
    d.configure(factor);
    std::vector<float> lr(2 * factor * 4100);
    for (size_t i = 0; i < lr.size() / 2; ++i) {
        lr[2 * i] = lr[2 * i + 1] = static_cast<float>(std::sin(kTwoPi * hz * static_cast<double>(i) / rate));
    }
    const std::vector<float> out = decimated(d, lr, lr.size() / 2);
    double sum = 0.0;
    for (size_t i = 100; i < out.size(); ++i) sum += 2.0 * out[i] * out[i];
    return 10.0 * std::log10(std::max(sum / static_cast<double>(out.size() - 100), 1e-20));
}

} // namespace

TEST_CASE("Decimator: flat to 10 kHz, and nothing folds onto it") {
    const double newRate = 44100.0;
    for (size_t factor : {2, 4, 8}) {
        CAPTURE(factor);
        const double rate = newRate * static_cast<double>(factor);
        for (int cycles : {10, 91, 453, 907}) {   // 110 Hz, 1, 5 and 10 kHz
            const double hz = cycles * newRate / 4000.0;
            const double folded = hz < 6000.0 ? -95.0 : -90.0;
            CAPTURE(hz);
            CHECK(std::fabs(gainDb(factor, hz, rate)) < 0.001);
            for (size_t k = 1; k <= factor / 2; ++k) {
                CAPTURE(k);
                CHECK(gainDb(factor, newRate * static_cast<double>(k) - hz, rate) < folded);
                if (k < factor / 2) CHECK(gainDb(factor, newRate * static_cast<double>(k) + hz, rate) < folded);
            }
        }
    }
}

TEST_CASE("Decimator: one of every factor samples, whatever the blocks") {
    std::vector<float> lr(2 * 10001);
    for (size_t i = 0; i < lr.size(); ++i) lr[i] = static_cast<float>(std::sin(0.01 * static_cast<double>(i)));
    for (size_t factor : {2, 4, 8}) {
        CAPTURE(factor);
        Decimator d;
        d.configure(factor);
        const std::vector<float> whole = decimated(d, lr, lr.size() / 2);
        CHECK(whole.size() == 10001 / factor);
        for (size_t block : {1, 3, 64, 1024, 1025}) {
            CAPTURE(block);
            d.reset();
            CHECK(decimated(d, lr, block) == whole);
        }
    }
}

TEST_CASE("Decimator: the mid, with broken samples read as silence") {
    Decimator d;
    d.configure(4);
    std::vector<float> lr(2 * 4096);
    for (size_t i = 0; i < lr.size() / 2; ++i) {
        lr[2 * i] = 0.5f;
        lr[2 * i + 1] = 0.1f;
    }
    CHECK(decimated(d, lr, 512).back() == doctest::Approx(0.3));
    lr[100] = std::nanf("");
    lr[201] = -INFINITY;
    lr[300] = 1e6f;
    const std::vector<float> out = decimated(d, lr, 512);
    for (float v : out) REQUIRE(std::fabs(v) < 0.4f);
    CHECK(out.back() == doctest::Approx(0.3));
}
