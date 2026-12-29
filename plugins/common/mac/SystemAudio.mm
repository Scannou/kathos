//
//  SystemAudio.mm
//  kathos-plugin-common
//

#include "kathos/plugin/SystemAudio.h"

#import <CoreAudio/AudioHardwareTapping.h>
#import <CoreAudio/CATapDescription.h>
#import <CoreAudio/CoreAudio.h>
#import <Foundation/Foundation.h>

#include <os/log.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <vector>

namespace kathos {

namespace {
    // Frames deinterleaved per sink call; longer IO buffers go out in pieces.
    constexpr uint32_t kChunkFrames = 4096;
    // After these many seconds the log says how much audio arrived: a silent
    // stream usually means the permission to record system audio is missing.
    constexpr int64_t kReportSeconds[] = {3, 15};
    // IO buffer asked of the aggregate device. Audio reaches the views once
    // per buffer, so a short one keeps them close to what is heard.
    constexpr UInt32 kIOBufferFrames = 128;

    os_log_t logger() {
        static os_log_t log = os_log_create("com.scannou.kathos", "system-audio");
        return log;
    }

    constexpr AudioObjectPropertyAddress kDefaultOutputAddress{
        kAudioHardwarePropertyDefaultOutputDevice, kAudioObjectPropertyScopeGlobal, kAudioObjectPropertyElementMain};

    template <class T>
    bool getProperty(AudioObjectID object, AudioObjectPropertySelector selector, T& value) {
        const AudioObjectPropertyAddress address{selector, kAudioObjectPropertyScopeGlobal,
                                                 kAudioObjectPropertyElementMain};
        UInt32 size = sizeof(T);
        return AudioObjectGetPropertyData(object, &address, 0, nullptr, &size, &value) == noErr && size == sizeof(T);
    }

    // What a change of on the output device restarts the stream: the tap keeps
    // running at the new rate, but what is known about it is old.
    constexpr AudioObjectPropertyAddress kOutputDeviceAddresses[] = {
        {kAudioDevicePropertyNominalSampleRate, kAudioObjectPropertyScopeGlobal, kAudioObjectPropertyElementMain},
        {kAudioDevicePropertyStreamConfiguration, kAudioObjectPropertyScopeOutput, kAudioObjectPropertyElementMain},
        {kAudioDevicePropertyPreferredChannelsForStereo, kAudioObjectPropertyScopeOutput,
         kAudioObjectPropertyElementMain},
    };

    // Seconds until a restart that failed is tried again.
    constexpr double kRetrySeconds = 1.0;

    // The default output device, as the tap needs it.
    struct OutputDevice {
        AudioObjectID device = kAudioObjectUnknown;
        NSString* uid = nil;
        uint32_t streamChannels = 0;   // channels of its first output stream
        uint32_t left = 0, right = 1;  // its stereo pair in that stream, 0-based
    };

    OutputDevice defaultOutputDevice() {
        OutputDevice out;
        AudioObjectID device = kAudioObjectUnknown;
        if (!getProperty(kAudioObjectSystemObject, kAudioHardwarePropertyDefaultOutputDevice, device) ||
            device == kAudioObjectUnknown)
            return out;
        out.device = device;
        CFStringRef uid = nullptr;
        if (getProperty(device, kAudioDevicePropertyDeviceUID, uid) && uid != nullptr)
            out.uid = (__bridge_transfer NSString*)uid;

        const AudioObjectPropertyAddress configAddress{kAudioDevicePropertyStreamConfiguration,
                                                       kAudioObjectPropertyScopeOutput, kAudioObjectPropertyElementMain};
        UInt32 size = 0;
        if (AudioObjectGetPropertyDataSize(device, &configAddress, 0, nullptr, &size) == noErr &&
            size >= sizeof(AudioBufferList)) {
            std::vector<uint8_t> bytes(size);
            auto* list = reinterpret_cast<AudioBufferList*>(bytes.data());
            if (AudioObjectGetPropertyData(device, &configAddress, 0, nullptr, &size, list) == noErr &&
                list->mNumberBuffers > 0)
                out.streamChannels = list->mBuffers[0].mNumberChannels;
        }

        // The channels macOS plays stereo on (System Settings > Sound, or
        // Audio MIDI Setup > Configure Speakers), 1-based.
        UInt32 stereo[2] = {1, 2};
        const AudioObjectPropertyAddress stereoAddress{kAudioDevicePropertyPreferredChannelsForStereo,
                                                       kAudioObjectPropertyScopeOutput, kAudioObjectPropertyElementMain};
        size = sizeof(stereo);
        if (AudioObjectGetPropertyData(device, &stereoAddress, 0, nullptr, &size, stereo) == noErr &&
            size == sizeof(stereo) && stereo[0] >= 1 && stereo[1] >= 1 && stereo[0] <= out.streamChannels &&
            stereo[1] <= out.streamChannels) {
            out.left = stereo[0] - 1;
            out.right = stereo[1] - 1;
        }
        return out;
    }

} // namespace

struct SystemAudioCapture::Impl {
    Sink sink = nullptr;
    void* context = nullptr;

    AudioObjectID tap = kAudioObjectUnknown;
    AudioObjectID device = kAudioObjectUnknown;
    AudioDeviceIOProcID ioProc = nullptr;
    AudioObjectPropertyListenerBlock outputListener = nil;   // the default output is another device
    AudioObjectID outputDevice = kAudioObjectUnknown;         // the default output when the stream opened
    AudioObjectPropertyListenerBlock deviceListener = nil;    // on outputDevice: kOutputDeviceAddresses
    bool wanted = false;    // between start() and stop()
    bool running = false;   // the stream is open; not while a restart is tried again
    // Set before the IO proc starts.
    double sampleRate = 0.0;
    bool planarTap = false;          // the tap delivers one buffer per channel
    uint32_t tapChannels = 2;        // all of them
    uint32_t left = 0, right = 1;    // the two read, 0-based
    float scratch[2][kChunkFrames];  // deinterleaved channels, IO thread only

    // What arrived since the stream started, for the log.
    std::atomic<uint64_t> frames{0};
    std::atomic<float> peak{0.0f};
    std::atomic<uint32_t> inputBuffers{0};
    // How old the input was when the IO proc ran (now - input time), in
    // microseconds: the last value and the largest.
    std::atomic<uint32_t> inputAge{0};
    std::atomic<uint32_t> inputAgeMax{0};
    // Bumped whenever the stream opens or closes, so a late report or
    // device-change notification can tell that its stream is gone.
    uint64_t generation = 0;
    // Outlives this object in blocks already queued on the main queue.
    std::shared_ptr<std::atomic<bool>> alive = std::make_shared<std::atomic<bool>>(true);

    bool open();
    void close();
    bool startStream();
    void stopStream();
    void restart(const char* why);
    void deliver(const AudioBufferList* input);

    static OSStatus ioCallback(AudioObjectID, const AudioTimeStamp* now, const AudioBufferList* input,
                               const AudioTimeStamp* inputTime, AudioBufferList*, const AudioTimeStamp*,
                               void* client) {
        Impl* impl = static_cast<Impl*>(client);
        if (now != nullptr && inputTime != nullptr && (now->mFlags & kAudioTimeStampHostTimeValid) &&
            (inputTime->mFlags & kAudioTimeStampHostTimeValid) && now->mHostTime >= inputTime->mHostTime) {
            const auto age = static_cast<uint32_t>(
                std::min<UInt64>(AudioConvertHostTimeToNanos(now->mHostTime - inputTime->mHostTime) / 1000,
                                 UINT32_MAX));
            impl->inputAge.store(age, std::memory_order_relaxed);
            if (age > impl->inputAgeMax.load(std::memory_order_relaxed))
                impl->inputAgeMax.store(age, std::memory_order_relaxed);
        }
        if (input != nullptr) impl->deliver(input);
        return noErr;
    }
};

// IO thread. The tap delivers float32, as one interleaved buffer or one
// buffer per channel; the sink takes planar channels. An aggregate device
// lists its sub-devices' input streams first and its taps' last, so the
// tap is read from the end of the list.
void SystemAudioCapture::Impl::deliver(const AudioBufferList* input) {
    const uint32_t count = input->mNumberBuffers;
    inputBuffers.store(count, std::memory_order_relaxed);
    const uint32_t tapBuffers = planarTap ? tapChannels : 1;
    if (count < tapBuffers) return;
    const AudioBuffer* tapBuffer = &input->mBuffers[count - tapBuffers];
    if (tapBuffer->mData == nullptr || tapBuffer->mNumberChannels == 0) return;

    const float* planar[2] = {nullptr, nullptr};
    uint32_t channels = 0;
    uint32_t total = 0;
    const float* interleaved = nullptr;
    uint32_t stride = 0;

    if (!planarTap && tapBuffer->mNumberChannels > 1) {
        interleaved = static_cast<const float*>(tapBuffer->mData);
        stride = tapBuffer->mNumberChannels;
        if (left >= stride || right >= stride) return;
        channels = 2;
        total = tapBuffer->mDataByteSize / (sizeof(float) * stride);
    } else {
        channels = std::min<uint32_t>(tapBuffers, 2);
        const uint32_t picked[2] = {channels == 2 ? left : 0, channels == 2 ? right : 0};
        total = UINT32_MAX;
        for (uint32_t c = 0; c < channels; ++c) {
            if (picked[c] >= tapBuffers) return;
            const AudioBuffer& b = tapBuffer[picked[c]];
            if (b.mData == nullptr) return;
            planar[c] = static_cast<const float*>(b.mData);
            total = std::min<uint32_t>(total, b.mDataByteSize / sizeof(float));
        }
    }

    const double age = inputAge.load(std::memory_order_relaxed) / 1e6;
    float loudest = 0.0f;
    for (uint32_t done = 0; done < total;) {
        const uint32_t n = std::min(kChunkFrames, total - done);
        const float* out[2] = {nullptr, nullptr};
        if (interleaved != nullptr) {
            const float* src = interleaved + static_cast<size_t>(done) * stride;
            for (uint32_t i = 0; i < n; ++i) {
                scratch[0][i] = src[static_cast<size_t>(i) * stride + left];
                scratch[1][i] = src[static_cast<size_t>(i) * stride + right];
            }
            out[0] = scratch[0];
            out[1] = scratch[1];
        } else {
            for (uint32_t c = 0; c < channels; ++c) out[c] = planar[c] + done;
        }
        for (uint32_t i = 0; i < n; ++i) loudest = std::max(loudest, std::fabs(out[0][i]));
        sink(context, out, channels, n, sampleRate, age);
        done += n;
    }

    frames.fetch_add(total, std::memory_order_relaxed);
    if (loudest > peak.load(std::memory_order_relaxed)) peak.store(loudest, std::memory_order_relaxed);
}

bool SystemAudioCapture::Impl::open() {
    if (@available(macOS 14.2, *)) {
        // Every process. This app plays nothing itself, so it needs no
        // exclusion. A device with more than two output channels is tapped
        // as it is, and its stereo pair read: the stereo tap mixes all of
        // its channels down, which on a 14-channel interface playing on 1/2
        // reads 17 dB low (2/14).
        const OutputDevice output = defaultOutputDevice();
        outputDevice = output.device;
        const bool deviceTap = output.uid != nil && output.streamChannels > 2;
        CATapDescription* description =
            deviceTap ? [[CATapDescription alloc] initExcludingProcesses:@[] andDeviceUID:output.uid withStream:0]
                      : [[CATapDescription alloc] initStereoGlobalTapButExcludeProcesses:@[]];
        description.name = @"Kathos system audio";
        description.privateTap = YES;
        description.muteBehavior = CATapUnmuted;
        OSStatus status = AudioHardwareCreateProcessTap(description, &tap);
        if (status != noErr || tap == kAudioObjectUnknown) {
            os_log_error(logger(), "cannot create the process tap (%d)", static_cast<int>(status));
            tap = kAudioObjectUnknown;
            return false;
        }

        AudioStreamBasicDescription format{};
        if (!getProperty(tap, kAudioTapPropertyFormat, format) || format.mFormatID != kAudioFormatLinearPCM ||
            !(format.mFormatFlags & kAudioFormatFlagIsFloat) || format.mBitsPerChannel != 32 ||
            format.mSampleRate <= 0) {
            os_log_error(logger(), "the tap's format is not 32-bit float PCM");
            return false;
        }

        planarTap = (format.mFormatFlags & kAudioFormatFlagIsNonInterleaved) != 0;
        tapChannels = std::max<uint32_t>(format.mChannelsPerFrame, 1);
        left = 0;
        right = tapChannels > 1 ? 1 : 0;
        if (deviceTap && output.left < tapChannels && output.right < tapChannels) {
            left = output.left;
            right = output.right;
        }

        // A private aggregate device carries the tap's stream. It holds the
        // tap alone: with the output device in it, an audio interface's own
        // inputs would be part of the stream too.
        NSDictionary* aggregate = @{
            @kAudioAggregateDeviceNameKey: @"Kathos System Audio",
            @kAudioAggregateDeviceUIDKey: NSUUID.UUID.UUIDString,
            @kAudioAggregateDeviceIsPrivateKey: @YES,
            @kAudioAggregateDeviceIsStackedKey: @NO,
            @kAudioAggregateDeviceTapAutoStartKey: @NO,
            @kAudioAggregateDeviceTapListKey: @[@{
                @kAudioSubTapUIDKey: description.UUID.UUIDString,
                @kAudioSubTapDriftCompensationKey: @YES,
            }],
        };
        status = AudioHardwareCreateAggregateDevice((__bridge CFDictionaryRef)aggregate, &device);
        if (status != noErr || device == kAudioObjectUnknown) {
            os_log_error(logger(), "cannot create the aggregate device (%d)", static_cast<int>(status));
            device = kAudioObjectUnknown;
            return false;
        }

        Float64 rate = 0.0;
        sampleRate = getProperty(device, kAudioDevicePropertyNominalSampleRate, rate) && rate > 0 ? rate
                                                                                                    : format.mSampleRate;
        frames.store(0);
        peak.store(0.0f);
        inputBuffers.store(0);
        inputAge.store(0);
        inputAgeMax.store(0);

        const AudioObjectPropertyAddress bufferAddress{kAudioDevicePropertyBufferFrameSize,
                                                       kAudioObjectPropertyScopeGlobal, kAudioObjectPropertyElementMain};
        UInt32 bufferFrames = kIOBufferFrames;
        if (AudioObjectSetPropertyData(device, &bufferAddress, 0, nullptr, sizeof(bufferFrames), &bufferFrames) !=
            noErr)
            os_log_error(logger(), "cannot set the IO buffer to %u frames", static_cast<unsigned>(kIOBufferFrames));
        bufferFrames = 0;
        getProperty(device, kAudioDevicePropertyBufferFrameSize, bufferFrames);
        UInt32 latency = 0, safety = 0;
        const AudioObjectPropertyAddress latencyAddress{kAudioDevicePropertyLatency, kAudioObjectPropertyScopeInput,
                                                        kAudioObjectPropertyElementMain};
        const AudioObjectPropertyAddress safetyAddress{kAudioDevicePropertySafetyOffset,
                                                       kAudioObjectPropertyScopeInput, kAudioObjectPropertyElementMain};
        UInt32 size = sizeof(latency);
        AudioObjectGetPropertyData(device, &latencyAddress, 0, nullptr, &size, &latency);
        size = sizeof(safety);
        AudioObjectGetPropertyData(device, &safetyAddress, 0, nullptr, &size, &safety);
        os_log(logger(), "IO buffer %u frames, input latency %u frames, safety offset %u frames",
               static_cast<unsigned>(bufferFrames), static_cast<unsigned>(latency), static_cast<unsigned>(safety));

        status = AudioDeviceCreateIOProcID(device, &Impl::ioCallback, this, &ioProc);
        if (status == noErr) status = AudioDeviceStart(device, ioProc);
        if (status != noErr) {
            os_log_error(logger(), "cannot start the stream (%d)", static_cast<int>(status));
            return false;
        }
        os_log(logger(), "started: %.0f Hz, tap %.0f Hz, %u channels, %{public}s, %{public}s, reading %u/%u",
               sampleRate, format.mSampleRate, static_cast<unsigned>(format.mChannelsPerFrame),
               planarTap ? "planar" : "interleaved", deviceTap ? "output device tap" : "stereo mixdown tap",
               static_cast<unsigned>(left + 1), static_cast<unsigned>(right + 1));
        return true;
    }
    return false;
}

void SystemAudioCapture::Impl::close() {
    if (device != kAudioObjectUnknown) {
        if (ioProc != nullptr) {
            AudioDeviceStop(device, ioProc);
            AudioDeviceDestroyIOProcID(device, ioProc);
            ioProc = nullptr;
        }
        AudioHardwareDestroyAggregateDevice(device);
        device = kAudioObjectUnknown;
    }
    if (tap != kAudioObjectUnknown) {
        if (@available(macOS 14.2, *)) AudioHardwareDestroyProcessTap(tap);
        tap = kAudioObjectUnknown;
    }
}

bool SystemAudioCapture::available() {
    if (@available(macOS 14.2, *)) return true;
    return false;
}

SystemAudioCapture::SystemAudioCapture(Sink sink, void* context) : _impl(std::make_unique<Impl>()) {
    _impl->sink = sink;
    _impl->context = context;
}

SystemAudioCapture::~SystemAudioCapture() {
    stop();
    _impl->alive->store(false);
}

bool SystemAudioCapture::Impl::startStream() {
    if (!open()) {
        close();
        return false;
    }
    running = true;
    const uint64_t started = ++generation;
    const std::shared_ptr<std::atomic<bool>> stillHere = alive;
    Impl* impl = this;

    deviceListener = ^(UInt32, const AudioObjectPropertyAddress*) {
        if (stillHere->load() && impl->generation == started) impl->restart("the output device's format changed");
    };
    for (const AudioObjectPropertyAddress& address : kOutputDeviceAddresses) {
        if (outputDevice != kAudioObjectUnknown)
            AudioObjectAddPropertyListenerBlock(outputDevice, &address, dispatch_get_main_queue(), deviceListener);
    }

    for (const int64_t seconds : kReportSeconds) {
        dispatch_after(dispatch_time(DISPATCH_TIME_NOW, seconds * static_cast<int64_t>(NSEC_PER_SEC)),
                       dispatch_get_main_queue(), ^{
            if (!stillHere->load() || impl->generation != started) return;
            os_log(logger(), "%llu frames in the first %lld s, peak %.5f, %u input buffers, input age %.1f ms (max %.1f)",
                   impl->frames.load(), static_cast<long long>(seconds), static_cast<double>(impl->peak.load()),
                   static_cast<unsigned>(impl->inputBuffers.load()), impl->inputAge.load() / 1000.0,
                   impl->inputAgeMax.load() / 1000.0);
        });
    }
    return true;
}

void SystemAudioCapture::Impl::stopStream() {
    ++generation;
    if (deviceListener != nil) {
        for (const AudioObjectPropertyAddress& address : kOutputDeviceAddresses) {
            if (outputDevice != kAudioObjectUnknown)
                AudioObjectRemovePropertyListenerBlock(outputDevice, &address, dispatch_get_main_queue(),
                                                       deviceListener);
        }
        deviceListener = nil;
    }
    if (running) close();
    running = false;
}

void SystemAudioCapture::Impl::restart(const char* why) {
    os_log(logger(), "%{public}s, restarting", why);
    stopStream();
    if (startStream()) return;
    // Not given up: nothing else would bring the audio back.
    const uint64_t failed = generation;
    const std::shared_ptr<std::atomic<bool>> stillHere = alive;
    Impl* impl = this;
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, static_cast<int64_t>(kRetrySeconds * NSEC_PER_SEC)),
                   dispatch_get_main_queue(), ^{
        if (stillHere->load() && impl->wanted && impl->generation == failed) impl->restart("trying again");
    });
}

bool SystemAudioCapture::start() {
    Impl* impl = _impl.get();
    if (impl->wanted) return true;

    // Before the stream opens, so that no change slips in between.
    const std::shared_ptr<std::atomic<bool>> alive = impl->alive;
    impl->outputListener = ^(UInt32, const AudioObjectPropertyAddress*) {
        if (!alive->load() || !impl->wanted) return;
        // Opened on this device already.
        if (impl->running && defaultOutputDevice().device == impl->outputDevice) return;
        impl->restart("the output device changed");
    };
    AudioObjectAddPropertyListenerBlock(kAudioObjectSystemObject, &kDefaultOutputAddress, dispatch_get_main_queue(),
                                        impl->outputListener);
    impl->wanted = true;
    if (impl->startStream()) return true;
    stop();
    return false;
}

void SystemAudioCapture::stop() {
    Impl* impl = _impl.get();
    if (!impl->wanted) return;
    impl->wanted = false;
    if (impl->outputListener != nil) {
        AudioObjectRemovePropertyListenerBlock(kAudioObjectSystemObject, &kDefaultOutputAddress,
                                               dispatch_get_main_queue(), impl->outputListener);
        impl->outputListener = nil;
    }
    impl->stopStream();
}

} // namespace kathos
