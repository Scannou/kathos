//
//  FrameClock.cpp
//  kathos-render
//

#include "FrameClock.h"

#include <dxgi.h>
#include <wrl/client.h>

#include <chrono>

namespace kathos::ui {

namespace {

using Microsoft::WRL::ComPtr;

// The screen's own end of the graphics card, which tells of its refreshes; null
// where there is none, as on a remote desktop.
ComPtr<IDXGIOutput> outputOf(HMONITOR screen) {
    ComPtr<IDXGIFactory1> factory;
    if (FAILED(CreateDXGIFactory1(__uuidof(IDXGIFactory1), reinterpret_cast<void**>(factory.GetAddressOf())))) return nullptr;
    ComPtr<IDXGIAdapter> adapter;
    for (UINT a = 0; SUCCEEDED(factory->EnumAdapters(a, adapter.ReleaseAndGetAddressOf())); ++a) {
        ComPtr<IDXGIOutput> output;
        for (UINT o = 0; SUCCEEDED(adapter->EnumOutputs(o, output.ReleaseAndGetAddressOf())); ++o) {
            DXGI_OUTPUT_DESC description{};
            if (SUCCEEDED(output->GetDesc(&description)) && description.Monitor == screen) return output;
        }
    }
    return nullptr;
}

} // namespace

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
    // A screen without an output is not looked for again at every frame.
    constexpr auto kLookAgain = 2s;
    ComPtr<IDXGIOutput> output;
    HMONITOR screen = nullptr;
    Clock::time_point last{}, looked{};
    while (!_stop.load()) {
        const Clock::time_point before = Clock::now();
        const HMONITOR on = MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST);
        if (on != screen || (!output && before - looked > kLookAgain)) {
            output = outputOf(on);
            screen = on;
            looked = before;
        }
        // Returns at the next refresh; at once when there is none to wait for,
        // as with the screen off.
        const bool waited = output && SUCCEEDED(output->WaitForVBlank());
        if (!waited) output.Reset();
        const Clock::time_point now = Clock::now();
        if (!waited || (now - before < 1ms && now - last < 4ms)) {
            std::this_thread::sleep_for(16ms);
        } else if (now - last < kMinInterval) {
            continue;
        }
        last = Clock::now();
        if (!_waiting.exchange(true) && !PostMessageW(window, message, 0, 0)) _waiting.store(false);
    }
}

} // namespace kathos::ui
