//
//  FrameClock.h
//  kathos-render
//
//  Sends a window a message at an even pace, in step with its screen, never a
//  second one before the first is done with: a busy main thread gets fewer
//  frames, not a queue of them.
//

#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <atomic>
#include <thread>

namespace kathos::ui {

class FrameClock {
public:
    FrameClock(HWND window, UINT message);
    ~FrameClock();
    FrameClock(const FrameClock&) = delete;
    FrameClock& operator=(const FrameClock&) = delete;

    // The window is done with the message.
    void done() { _waiting.store(false); }
    // The time of the frame the message is for, in seconds: what moves is drawn
    // where it is then, however late the window gets to it.
    double time() const { return _time.load(); }

private:
    void run(HWND window, UINT message);

    std::atomic<bool> _waiting{false};
    std::atomic<double> _time{0.0};
    const HANDLE _stop;
    std::thread _thread;
};

} // namespace kathos::ui
