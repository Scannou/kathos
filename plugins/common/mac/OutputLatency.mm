//
//  OutputLatency.mm
//  kathos-plugin-common
//

#include "kathos/plugin/OutputLatency.h"

#import <CoreAudio/CoreAudio.h>
#import <Foundation/Foundation.h>

#include <os/log.h>
#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <mutex>
#include <vector>

namespace kathos {

namespace {
    constexpr double kCheckSeconds = 1.0;
    // The user's defaults the corrections are in, whatever the host: one number
    // per device, by its UID.
    NSString* const kDefaults = @"com.scannou.kathos.output-delay";

    os_log_t logger() {
        static os_log_t log = os_log_create("com.scannou.kathos", "output-latency");
        return log;
    }

    template <class T>
    T property(AudioObjectID object, AudioObjectPropertySelector selector, AudioObjectPropertyScope scope) {
        const AudioObjectPropertyAddress address{selector, scope, kAudioObjectPropertyElementMain};
        T value{};
        UInt32 size = sizeof(T);
        const OSStatus status = AudioObjectGetPropertyData(object, &address, 0, nullptr, &size, &value);
        return status == noErr && size == sizeof(T) ? value : T{};
    }

    std::vector<AudioObjectID> objects(AudioObjectID object, AudioObjectPropertySelector selector,
                                       AudioObjectPropertyScope scope) {
        const AudioObjectPropertyAddress address{selector, scope, kAudioObjectPropertyElementMain};
        UInt32 size = 0;
        if (AudioObjectGetPropertyDataSize(object, &address, 0, nullptr, &size) != noErr) return {};
        std::vector<AudioObjectID> out(size / sizeof(AudioObjectID));
        if (out.empty() || AudioObjectGetPropertyData(object, &address, 0, nullptr, &size, out.data()) != noErr) return {};
        out.resize(size / sizeof(AudioObjectID));
        return out;
    }

    AudioObjectID defaultOutput() {
        return property<AudioObjectID>(kAudioObjectSystemObject, kAudioHardwarePropertyDefaultOutputDevice,
                                       kAudioObjectPropertyScopeGlobal);
    }

    // The device this process plays on. Unknown when it plays on none: a host
    // can run its plugins in a process of their own.
    AudioObjectID hostOutput() {
        if (@available(macOS 14.2, *)) {
            const AudioObjectPropertyAddress address{kAudioHardwarePropertyTranslatePIDToProcessObject,
                                                     kAudioObjectPropertyScopeGlobal, kAudioObjectPropertyElementMain};
            const pid_t pid = getpid();
            AudioObjectID process = kAudioObjectUnknown;
            UInt32 size = sizeof(process);
            if (AudioObjectGetPropertyData(kAudioObjectSystemObject, &address, sizeof(pid), &pid, &size, &process) != noErr ||
                process == kAudioObjectUnknown)
                return kAudioObjectUnknown;
            const auto devices = objects(process, kAudioProcessPropertyDevices, kAudioObjectPropertyScopeOutput);
            if (devices.empty()) return kAudioObjectUnknown;
            const AudioObjectID preferred = defaultOutput();
            return std::find(devices.begin(), devices.end(), preferred) != devices.end() ? preferred : devices.front();
        }
        return kAudioObjectUnknown;
    }

    NSString* uidOf(AudioObjectID device) {
        if (device == kAudioObjectUnknown) return nil;
        return (__bridge_transfer NSString*)property<CFStringRef>(device, kAudioDevicePropertyDeviceUID,
                                                                  kAudioObjectPropertyScopeGlobal);
    }

    int storedCorrection(NSString* uid) {
        const auto app = (__bridge CFStringRef)kDefaults;
        CFPreferencesAppSynchronize(app);   // another plugin may have changed it
        const id value = (__bridge_transfer id)CFPreferencesCopyAppValue((__bridge CFStringRef)uid, app);
        return [value isKindOfClass:NSNumber.class] ? std::clamp([value intValue], -1000, 1000) : 0;
    }

    double latencyOf(AudioObjectID device, bool withBuffer) {
        if (device == kAudioObjectUnknown) return 0.0;
        const auto rate = property<Float64>(device, kAudioDevicePropertyNominalSampleRate, kAudioObjectPropertyScopeGlobal);
        if (rate <= 0) return 0.0;
        constexpr AudioObjectPropertyScope output = kAudioObjectPropertyScopeOutput;
        double frames = property<UInt32>(device, kAudioDevicePropertyLatency, output);
        frames += property<UInt32>(device, kAudioDevicePropertySafetyOffset, output);
        const auto streams = objects(device, kAudioDevicePropertyStreams, output);
        if (!streams.empty())
            frames += property<UInt32>(streams.front(), kAudioStreamPropertyLatency, kAudioObjectPropertyScopeGlobal);
        // This process's own buffer, which it fills ahead of the device.
        if (withBuffer) frames += property<UInt32>(device, kAudioDevicePropertyBufferFrameSize, output);
        return frames / rate;
    }
} // namespace

struct OutputLatency::Impl {
    std::atomic<double> seconds{0.0};
    std::atomic<bool> known{false};
    std::atomic<int> correction{0};
    std::mutex mutex;      // the device and its stored correction
    NSString* uid = nil;
    dispatch_source_t timer = nil;   // main thread

    void check(Of of) {
        const bool host = of == Of::Host;
        const AudioObjectID device = host ? hostOutput() : defaultOutput();
        const double now = latencyOf(device, host);
        NSString* const deviceUid = uidOf(device);
        {
            const std::lock_guard<std::mutex> lock(mutex);
            uid = deviceUid;
            correction.store(uid ? storedCorrection(uid) : 0, std::memory_order_relaxed);
            known.store(uid != nil, std::memory_order_relaxed);
        }
        const double before = seconds.exchange(now, std::memory_order_relaxed);
        if (std::fabs(now - before) > 0.001)
            os_log(logger(), "output device %u: %.1f ms", static_cast<unsigned>(device), now * 1000.0);
    }
};

bool OutputLatency::available() { return true; }

OutputLatency::OutputLatency() : _impl(std::make_shared<Impl>()) {}
OutputLatency::~OutputLatency() { stop(); }

void OutputLatency::watch(Of of) {
    if (_impl->timer) return;
    // Off the main thread: a device that comes or goes can take a while to
    // answer.
    _impl->timer = dispatch_source_create(DISPATCH_SOURCE_TYPE_TIMER, 0, 0, dispatch_get_global_queue(QOS_CLASS_UTILITY, 0));
    // A last check can still be running when this is gone.
    const std::weak_ptr<Impl> weak = _impl;
    dispatch_source_set_event_handler(_impl->timer, ^{
        if (const std::shared_ptr<Impl> impl = weak.lock()) impl->check(of);
    });
    const auto period = static_cast<uint64_t>(kCheckSeconds * NSEC_PER_SEC);
    dispatch_source_set_timer(_impl->timer, DISPATCH_TIME_NOW, period, period / 5);
    dispatch_resume(_impl->timer);
}

void OutputLatency::stop() {
    if (!_impl->timer) return;
    dispatch_source_cancel(_impl->timer);
    _impl->timer = nil;
}

double OutputLatency::seconds() const { return _impl->seconds.load(std::memory_order_relaxed); }
bool OutputLatency::hasDevice() const { return _impl->known.load(std::memory_order_relaxed); }
int OutputLatency::correctionMs() const { return _impl->correction.load(std::memory_order_relaxed); }

void OutputLatency::setCorrectionMs(int milliseconds) {
    const std::lock_guard<std::mutex> lock(_impl->mutex);
    if (!_impl->uid) return;
    _impl->correction.store(milliseconds, std::memory_order_relaxed);
    const auto app = (__bridge CFStringRef)kDefaults;
    CFPreferencesSetAppValue((__bridge CFStringRef)_impl->uid,
                             milliseconds != 0 ? (__bridge CFPropertyListRef)@(milliseconds) : nullptr, app);
    CFPreferencesAppSynchronize(app);
}

} // namespace kathos
