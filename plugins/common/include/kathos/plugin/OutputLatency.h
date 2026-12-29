//
//  OutputLatency.h
//  kathos-plugin-common
//
//  How long audio takes from the output device's buffer to the ear, as the
//  system reports it: about 1 ms on a USB interface, 150 to 300 ms on Bluetooth
//  headphones. That figure can be wrong, so the user can correct it: each device
//  keeps its correction, for every Kathos plugin and app of the user's. The
//  displays wait that long (PluginBase::displayDelay). One
//  implementation per system, chosen by the build.
//

#pragma once

#include <memory>

namespace kathos {

class OutputLatency {
public:
    enum class Of {
        System,   // the default output device: what the computer plays
        Host,     // the device this process plays on: the host's own choice
    };

    // The system reports latencies that can be relied on.
    static bool available();

    OutputLatency();
    ~OutputLatency();
    OutputLatency(const OutputLatency&) = delete;
    OutputLatency& operator=(const OutputLatency&) = delete;

    // Main thread. Look at the device now and every second, off the main
    // thread, until stop().
    void watch(Of of);
    void stop();

    // In seconds, as last seen; 0 while it is not known. Any thread, also a
    // realtime one.
    double seconds() const;

    // The device is known, and with it its correction. Any thread.
    bool hasDevice() const;
    // Milliseconds to add to seconds() for this device; 0 without one. Other
    // plugins see a change within a second. Get on any thread, set on the main
    // thread.
    int correctionMs() const;
    void setCorrectionMs(int milliseconds);

private:
    struct Impl;
    std::shared_ptr<Impl> _impl;
};

} // namespace kathos
