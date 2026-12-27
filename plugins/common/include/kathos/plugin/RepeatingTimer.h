//
//  RepeatingTimer.h
//  kathos-plugin-common
//
//  Calls a function every so often, with an editor open or not. One
//  implementation per system (mac/, win/), chosen by the build.
//

#pragma once

#include <functional>
#include <memory>

namespace kathos {

class RepeatingTimer {
public:
    // `tick` runs on the main thread or on one of the system's, never twice at
    // once. A last call can still be on its way when the timer is gone: `tick`
    // owns what it uses.
    RepeatingTimer(double seconds, std::function<void()> tick);
    // From any thread.
    ~RepeatingTimer();
    RepeatingTimer(const RepeatingTimer&) = delete;
    RepeatingTimer& operator=(const RepeatingTimer&) = delete;

private:
    struct Impl;
    Impl* _impl;
};

} // namespace kathos
