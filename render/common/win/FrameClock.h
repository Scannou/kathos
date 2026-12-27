//
//  FrameClock.h
//  kathos-render
//
//  Sends a window a message once per refresh of the screen, never a second
//  one before the first is done with: a busy main thread gets fewer frames, not
//  a queue of them.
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

private:
    void run(HWND window, UINT message);

    std::atomic<bool> _stop{false}, _waiting{false};
    std::thread _thread;
};

} // namespace kathos::ui
