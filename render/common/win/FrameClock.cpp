//
//  FrameClock.cpp
//  kathos-render
//

#include "FrameClock.h"

#include <dwmapi.h>

#include <chrono>

namespace kathos::ui {

FrameClock::FrameClock(HWND window, UINT message) : _thread([this, window, message] { run(window, message); }) {}

FrameClock::~FrameClock() {
    _stop.store(true);
    _thread.join();
}

void FrameClock::run(HWND window, UINT message) {
    using Clock = std::chrono::steady_clock;
    using namespace std::chrono_literals;
    // Shortest time between frames. On fast screens this takes every second (or
    // third) refresh: an even 60-90 fps instead of drawing at up to 240 Hz.
    constexpr auto kMinInterval = 10500us;
    Clock::time_point last{};
    while (!_stop.load()) {
        // Returns after the next refresh; at once when there is none to wait
        // for, as with the screen off.
        const Clock::time_point before = Clock::now();
        const HRESULT waited = DwmFlush();
        const Clock::time_point now = Clock::now();
        if (FAILED(waited) || (now - before < 1ms && now - last < 4ms)) {
            std::this_thread::sleep_for(16ms);
        } else if (now - last < kMinInterval) {
            continue;
        }
        last = Clock::now();
        if (!_waiting.exchange(true) && !PostMessageW(window, message, 0, 0)) _waiting.store(false);
    }
}

} // namespace kathos::ui
