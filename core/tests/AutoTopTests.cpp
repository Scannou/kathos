//
//  AutoTopTests.cpp
//  kathos-core-tests
//

#include <kathos/core/AutoTop.h>

#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <limits>

using kathos::AutoTop;

namespace {

constexpr double kFrame = 1.0 / 60.0;
constexpr float kSilence = -std::numeric_limits<float>::infinity();

// Headroom 6 dB (up at 3 dB below the top), 5 dB steps, 5 s hold.
AutoTop rider(float startTop = -8.0f) {
    AutoTop a;
    AutoTop::Settings s;
    s.headroomDb = 6.0f;
    s.minTopDb = -60.0f;
    s.maxTopDb = 0.0f;
    a.configure(s);
    a.reset(startTop);
    return a;
}

// `seconds` of a steady level, one display frame at a time.
float hold(AutoTop& a, float levelDb, double seconds) {
    float top = a.topDb();
    for (double t = 0.0; t < seconds - 1e-9; t += kFrame) top = a.process(levelDb, kFrame);
    return top;
}

} // namespace

TEST_CASE("AutoTop: starts at the display's own top") {
    AutoTop a = rider(-8.0f);
    CHECK(a.topDb() == -8.0f);
    // Nothing shown yet: it stays.
    CHECK(a.process(kSilence, kFrame) == -8.0f);
    CHECK(a.process(-150.0f, kFrame) == -8.0f);
    // No time, no change.
    CHECK(a.process(-1.0f, 0.0) == -8.0f);
}

TEST_CASE("AutoTop: a level near the top raises it to a step at once") {
    AutoTop a = rider(-30.0f);
    // -14 needs -14 + 6 = -8, so the step at -5.
    const float first = a.process(-14.0f, kFrame);
    CHECK(a.targetDb() == -5.0f);
    // What is shown fits from the first frame, then the top glides on.
    CHECK(first >= -14.0f);
    CHECK(first < -5.0f);
    CHECK(hold(a, -14.0f, 1.0) == -5.0f);
    // Never past the highest top.
    a.process(3.0f, kFrame);
    CHECK(a.targetDb() == 0.0f);
    CHECK(hold(a, 3.0f, 1.0) == 0.0f);
}

TEST_CASE("AutoTop: up only within half the headroom of the top") {
    AutoTop a = rider(-5.0f);
    // 4 dB below the top: stays.
    CHECK(hold(a, -9.0f, 1.0) == -5.0f);
    // 2 dB below: up to the step where it is 6 dB down.
    a.process(-7.0f, kFrame);
    CHECK(a.targetDb() == 0.0f);
}

TEST_CASE("AutoTop: beats and quiet bars leave the top exactly still") {
    AutoTop a = rider(-30.0f);
    hold(a, -14.0f, 1.0);
    REQUIRE(a.topDb() == -5.0f);
    // Kick and gap, 120 bpm, with a quieter bar now and then: every frame
    // reads -5.
    float lowest = 0.0f, highest = -100.0f;
    for (int beat = 0; beat < 120; ++beat) {
        const float kick = beat % 8 < 6 ? -14.0f : -20.0f;
        for (float level : {kick, -24.0f}) {
            for (double t = 0.0; t < 0.25; t += kFrame) {
                const float top = a.process(level, kFrame);
                lowest = std::min(lowest, top);
                highest = std::max(highest, top);
            }
        }
    }
    CHECK(lowest == -5.0f);
    CHECK(highest == -5.0f);
}

TEST_CASE("AutoTop: comes down only after the hold, to where the loudest fits") {
    AutoTop a = rider(-30.0f);
    hold(a, -14.0f, 1.0);
    // Quiet, but not yet for the hold.
    CHECK(hold(a, -40.0f, 4.9) == -5.0f);
    // Past it: -40 needs -34, so -30.
    hold(a, -40.0f, 0.2);
    CHECK(a.targetDb() == -30.0f);
    CHECK(hold(a, -40.0f, 1.0) == -30.0f);
    // Never below the lowest top.
    CHECK(hold(a, -90.0f, 12.0) == -60.0f);
}

TEST_CASE("AutoTop: the step down fits the loudest level of the quiet stretch") {
    AutoTop a = rider(-30.0f);
    hold(a, -14.0f, 1.0);
    hold(a, -40.0f, 2.0);
    hold(a, -27.0f, 0.5);   // needs -21, so -20: still a step below -5
    hold(a, -40.0f, 3.0);
    CHECK(a.targetDb() == -20.0f);
}

TEST_CASE("AutoTop: one loud moment starts the hold again") {
    AutoTop a = rider(-30.0f);
    hold(a, -14.0f, 1.0);
    hold(a, -40.0f, 4.0);
    a.process(-12.0f, kFrame);   // needs the step it is on
    CHECK(hold(a, -40.0f, 4.0) == -5.0f);
    CHECK(hold(a, -40.0f, 1.5) < -5.0f);
}

TEST_CASE("AutoTop: silence holds the top and pauses the hold") {
    AutoTop a = rider(-30.0f);
    hold(a, -14.0f, 1.0);
    hold(a, -40.0f, 3.0);
    CHECK(hold(a, kSilence, 20.0) == -5.0f);
    CHECK(hold(a, -120.0f, 20.0) == -5.0f);
    // The quiet time before the silence still counts.
    CHECK(hold(a, -40.0f, 1.5) == -5.0f);
    hold(a, -40.0f, 0.6);
    CHECK(a.targetDb() == -30.0f);
}

TEST_CASE("AutoTop: a start between steps lands on a step") {
    AutoTop a = rider(-8.0f);
    hold(a, -40.0f, 5.1);
    CHECK(hold(a, -40.0f, 1.0) == -30.0f);
}

TEST_CASE("AutoTop: reset forgets the hold") {
    AutoTop a = rider(-30.0f);
    hold(a, -14.0f, 1.0);
    hold(a, -40.0f, 4.5);
    a.reset(-5.0f);
    CHECK(a.topDb() == -5.0f);
    CHECK(hold(a, -40.0f, 4.5) == -5.0f);
}
