//
//  RepeatingTimer.cpp
//  kathos-plugin-common
//
//  A timer of the system's thread pool: a host may make a plugin on a thread
//  that never looks at its messages, where a window's timer would not run.
//

#include "kathos/plugin/RepeatingTimer.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <mutex>
#include <utility>

namespace kathos {

struct RepeatingTimer::Impl {
    std::function<void()> tick;
    PTP_TIMER timer = nullptr;
    std::mutex once;

    explicit Impl(std::function<void()> t) : tick(std::move(t)) {}

    static void CALLBACK fire(PTP_CALLBACK_INSTANCE, void* context, PTP_TIMER) {
        auto* self = static_cast<Impl*>(context);
        // Late, the next call can come before this one is done.
        const std::unique_lock<std::mutex> lock(self->once, std::try_to_lock);
        if (lock) self->tick();
    }
};

RepeatingTimer::RepeatingTimer(double seconds, std::function<void()> tick) : _impl(new Impl(std::move(tick))) {
    _impl->timer = CreateThreadpoolTimer(&Impl::fire, _impl, nullptr);
    if (!_impl->timer) return;
    const auto milliseconds = static_cast<DWORD>(seconds * 1000.0);
    // The first one from now on, in units of 100 ns, negative as it is not a date.
    ULARGE_INTEGER first{};
    first.QuadPart = static_cast<ULONGLONG>(-static_cast<LONGLONG>(milliseconds) * 10'000);
    FILETIME due{first.LowPart, first.HighPart};
    SetThreadpoolTimer(_impl->timer, &due, milliseconds, milliseconds / 5);
}

RepeatingTimer::~RepeatingTimer() {
    if (_impl->timer) {
        SetThreadpoolTimer(_impl->timer, nullptr, 0, 0);
        WaitForThreadpoolTimerCallbacks(_impl->timer, TRUE);
        CloseThreadpoolTimer(_impl->timer);
    }
    delete _impl;
}

} // namespace kathos
