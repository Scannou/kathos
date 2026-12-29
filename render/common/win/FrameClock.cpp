//
//  FrameClock.cpp
//  kathos-render
//
//  A timer set for the times the screen refreshes at. The calls that wait for a
//  refresh (DwmFlush, IDXGIOutput::WaitForVBlank) miss some of them.
//

#include "FrameClock.h"

#include <dwmapi.h>

#include <algorithm>
#include <cmath>

#ifndef CREATE_WAITABLE_TIMER_HIGH_RESOLUTION
#define CREATE_WAITABLE_TIMER_HIGH_RESOLUTION 0x00000002
#endif

namespace kathos::ui {

namespace {

// Shortest time between frames. On screens faster than 125 Hz this takes every
// second (or third) refresh: an even 65-125 fps instead of drawing at up to 360 Hz.
constexpr double kMinInterval = 0.0080;
constexpr double kLookAgain = 1.0;   // whether the window is on another screen

// Seconds on the clock the system gives the refreshes' times in.
double secondsOf(uint64_t count) {
    static const double perSecond = [] {
        LARGE_INTEGER f{};
        QueryPerformanceFrequency(&f);
        return static_cast<double>(f.QuadPart);
    }();
    return static_cast<double>(count) / perSecond;
}

double now() {
    LARGE_INTEGER count{};
    QueryPerformanceCounter(&count);
    return secondsOf(static_cast<uint64_t>(count.QuadPart));
}

struct Refresh {
    double period = 1.0 / 60.0;
    double at = 0.0;   // one of them; 0: not known
};

// Of the screen the window is on, to a whole number of refreshes a second.
double periodOf(HWND window) {
    MONITORINFOEXW info{};
    info.cbSize = sizeof info;
    DEVMODEW mode{};
    mode.dmSize = sizeof mode;
    if (!GetMonitorInfoW(MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST), &info) ||
        !EnumDisplaySettingsW(info.szDevice, ENUM_CURRENT_SETTINGS, &mode) || mode.dmDisplayFrequency < 20) {
        return 1.0 / 60.0;   // 0 and 1 stand for "the default"
    }
    return 1.0 / mode.dmDisplayFrequency;
}

// The desktop's exact times are one screen's: taken where they can be this one's.
Refresh refreshOf(double period) {
    DWM_TIMING_INFO timing{};
    timing.cbSize = sizeof timing;
    if (FAILED(DwmGetCompositionTimingInfo(nullptr, &timing)) || timing.qpcRefreshPeriod == 0) return {period, 0.0};
    const double exact = secondsOf(timing.qpcRefreshPeriod);
    if (std::fabs(exact - period) > 0.02 * period) return {period, 0.0};
    return {exact, secondsOf(timing.qpcVBlank)};
}

// When the frame after the one at `last` is due.
double nextAfter(double last, const Refresh& refresh) {
    const double interval = refresh.period * std::max(1.0, std::ceil(kMinInterval / refresh.period));
    const double due = last + interval, time = now();
    // Late, as after the PC slept: on from here.
    const double next = due > time ? due : time;
    if (refresh.at <= 0.0) return next;
    const double refreshes = (next - refresh.at) / refresh.period;
    return refresh.at + refresh.period * (due > time ? std::round(refreshes) : std::ceil(refreshes));
}

} // namespace

FrameClock::FrameClock(HWND window, UINT message)
    : _stop(CreateEventW(nullptr, TRUE, FALSE, nullptr)), _thread([this, window, message] { run(window, message); }) {}

FrameClock::~FrameClock() {
    SetEvent(_stop);
    _thread.join();
    CloseHandle(_stop);
}

void FrameClock::run(HWND window, UINT message) {
    HANDLE timer = CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
    if (!timer) timer = CreateWaitableTimerW(nullptr, FALSE, nullptr);
    if (!timer) return;
    double frame = now(), looked = 0.0, period = 0.0;
    for (;;) {
        if (frame - looked > kLookAgain) {
            period = periodOf(window);
            looked = frame;
        }
        frame = nextAfter(frame, refreshOf(period));
        LARGE_INTEGER due{};   // from now on, in units of 100 ns: negative
        due.QuadPart = -std::max<LONGLONG>(1, std::llround((frame - now()) * 1e7));
        SetWaitableTimer(timer, &due, 0, nullptr, nullptr, FALSE);
        const HANDLE either[] = {_stop, timer};
        if (WaitForMultipleObjects(2, either, FALSE, INFINITE) != WAIT_OBJECT_0 + 1) break;
        if (_waiting.exchange(true)) continue;
        _time.store(frame);
        if (!PostMessageW(window, message, 0, 0)) _waiting.store(false);
    }
    CloseHandle(timer);
}

} // namespace kathos::ui
