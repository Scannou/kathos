//
//  RepeatingTimer.cpp
//  kathos-plugin-common
//
//  A dispatch timer on the main queue.
//

#include "kathos/plugin/RepeatingTimer.h"

#include <dispatch/dispatch.h>

#include <cstdint>
#include <utility>

namespace kathos {

struct RepeatingTimer::Impl {
    std::function<void()> tick;
    dispatch_source_t source = nullptr;

    static void fire(void* context) { static_cast<Impl*>(context)->tick(); }

    // The timer is cancelled: nothing refers to this any more.
    static void finish(void* context) {
        auto* self = static_cast<Impl*>(context);
        dispatch_release(self->source);
        delete self;
    }
};

RepeatingTimer::RepeatingTimer(double seconds, std::function<void()> tick) : _impl(new Impl{std::move(tick)}) {
    _impl->source = dispatch_source_create(DISPATCH_SOURCE_TYPE_TIMER, 0, 0, dispatch_get_main_queue());
    if (!_impl->source) return;
    const auto period = static_cast<uint64_t>(seconds * 1e9);
    dispatch_set_context(_impl->source, _impl);
    dispatch_source_set_event_handler_f(_impl->source, &Impl::fire);
    dispatch_source_set_cancel_handler_f(_impl->source, &Impl::finish);
    dispatch_source_set_timer(_impl->source, dispatch_time(DISPATCH_TIME_NOW, static_cast<int64_t>(period)), period, period / 5);
    dispatch_resume(_impl->source);
}

RepeatingTimer::~RepeatingTimer() {
    // A call may be on its way: the rest goes once the timer has let go.
    if (_impl->source) dispatch_source_cancel(_impl->source);
    else delete _impl;
}

} // namespace kathos
