//
//  SystemAudio.h
//  kathos-plugin-common
//
//  Everything the computer plays, as one stereo stream. The standalone apps
//  analyse this instead of an input device; no loopback driver is needed. One
//  implementation per system, chosen by the build:
//  - macOS 14.2+: a Core Audio process tap on all processes, read through a
//    private aggregate device. macOS asks the user once for permission to
//    record system audio; without it the stream is silent.
//  - Windows: the default output's WASAPI loopback.
//

#pragma once

#include <cstdint>
#include <memory>

namespace kathos {

class SystemAudioCapture {
public:
    // Called on a realtime thread of the system's with planar float channels
    // (one or two) at `sampleRate`, `age` seconds after the system mixed them
    // (0 where that is not known). Must not allocate, lock or log.
    using Sink = void (*)(void* context, const float* const* channels, uint32_t channelCount, uint32_t frames,
                          double sampleRate, double age);

    // This system can do it.
    static bool available();

    SystemAudioCapture(Sink sink, void* context);
    ~SystemAudioCapture();
    SystemAudioCapture(const SystemAudioCapture&) = delete;
    SystemAudioCapture& operator=(const SystemAudioCapture&) = delete;

    // Main thread. false when it cannot be set up. From then on until
    // stop() the stream follows the default output device, its sample rate and
    // its channels: it restarts when one changes, and tries again when that
    // fails (a device may take a moment to come up). On Windows it also starts
    // without a device, and takes the first that comes.
    bool start();
    // Main thread. No sink call is in flight once this returns.
    void stop();

private:
    struct Impl;
    std::unique_ptr<Impl> _impl;
};

} // namespace kathos
