//
//  SystemAudio.cpp
//  kathos-plugin-common
//
//  What the PC plays, from the default output's WASAPI loopback, on a thread of
//  its own.
//

#include "kathos/plugin/SystemAudio.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <audioclient.h>
#include <avrt.h>
#include <mmdeviceapi.h>
#include <mmreg.h>
#include <wrl/client.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <future>
#include <memory>
#include <string>
#include <thread>
#include <vector>

namespace kathos {

namespace {

using Microsoft::WRL::ComPtr;
using Clock = std::chrono::steady_clock;

// Frames handed over at a time; longer packets go out in pieces.
constexpr uint32_t kChunkFrames = 4096;
constexpr DWORD kPollMilliseconds = 5;
// The default output is looked at this often, and one that failed tried again.
constexpr std::chrono::milliseconds kDeviceCheck{1000};
// While nothing plays there are no packets at all. After this long the time that
// passes is handed over as silence, so that displays move on.
constexpr std::chrono::milliseconds kQuiet{40};
// At most this much at a time: the clock goes on while the PC sleeps, and hours of
// silence are nothing to show.
constexpr double kMostQuietSeconds = 1.0;
constexpr REFERENCE_TIME kBuffer = 2'000'000;   // 200 ms, in units of 100 ns

struct CoTaskFree {
    void operator()(void* p) const { CoTaskMemFree(p); }
};

bool isFloat(const WAVEFORMATEX& f) {
    if (f.wBitsPerSample != 32) return false;
    if (f.wFormatTag == WAVE_FORMAT_IEEE_FLOAT) return true;
    // Such a subformat's GUID starts with the plain format's number.
    return f.wFormatTag == WAVE_FORMAT_EXTENSIBLE &&
           reinterpret_cast<const WAVEFORMATEXTENSIBLE&>(f).SubFormat.Data1 == WAVE_FORMAT_IEEE_FLOAT;
}

// The default output, listened to.
class Loopback {
public:
    static std::wstring defaultOutput(IMMDeviceEnumerator* devices) {
        ComPtr<IMMDevice> device;
        LPWSTR id = nullptr;
        if (FAILED(devices->GetDefaultAudioEndpoint(eRender, eConsole, &device)) || FAILED(device->GetId(&id))) return {};
        const std::unique_ptr<wchar_t, CoTaskFree> owned(id);
        return id;
    }

    bool open(IMMDeviceEnumerator* devices) {
        close();
        ComPtr<IMMDevice> device;
        WAVEFORMATEX* format = nullptr;
        if (FAILED(devices->GetDefaultAudioEndpoint(eRender, eConsole, &device)) ||
            FAILED(device->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr, reinterpret_cast<void**>(_client.GetAddressOf()))) ||
            FAILED(_client->GetMixFormat(&format))) {
            close();
            return false;
        }
        const std::unique_ptr<WAVEFORMATEX, CoTaskFree> owned(format);
        // What the system mixes in is always this.
        if (!isFloat(*format) ||
            FAILED(_client->Initialize(AUDCLNT_SHAREMODE_SHARED, AUDCLNT_STREAMFLAGS_LOOPBACK, kBuffer, 0, format, nullptr)) ||
            FAILED(_client->GetService(__uuidof(IAudioCaptureClient), reinterpret_cast<void**>(_capture.GetAddressOf()))) ||
            FAILED(_client->Start())) {
            close();
            return false;
        }
        _rate = format->nSamplesPerSec;
        _channels = format->nChannels;
        _output = defaultOutput(devices);
        return true;
    }

    void close() {
        if (_client) _client->Stop();
        _capture.Reset();
        _client.Reset();
    }

    bool isOpen() const { return _capture != nullptr; }
    const std::wstring& output() const { return _output; }
    double rate() const { return _rate; }
    uint32_t channels() const { return _channels; }

    // Hand over what has come: hear(samples, frames), interleaved, null for
    // silence. False when the device is gone.
    template <class Hear>
    bool read(Hear&& hear) {
        for (;;) {
            UINT32 waiting = 0;
            if (FAILED(_capture->GetNextPacketSize(&waiting))) return false;
            if (waiting == 0) return true;
            BYTE* data = nullptr;
            UINT32 frames = 0;
            DWORD flags = 0;
            if (FAILED(_capture->GetBuffer(&data, &frames, &flags, nullptr, nullptr))) return false;
            hear((flags & AUDCLNT_BUFFERFLAGS_SILENT) != 0 ? nullptr : reinterpret_cast<const float*>(data), frames);
            if (FAILED(_capture->ReleaseBuffer(frames))) return false;
        }
    }

private:
    ComPtr<IAudioClient> _client;
    ComPtr<IAudioCaptureClient> _capture;
    std::wstring _output;
    double _rate = 0.0;
    uint32_t _channels = 0;
};

} // namespace

struct SystemAudioCapture::Impl {
    const Sink sink;
    void* const context;
    const HANDLE stop = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    std::thread thread;

    Impl(Sink s, void* c) : sink(s), context(c) {}
    ~Impl() { CloseHandle(stop); }

    // `samples` interleaved, null for silence: its first two channels, as planes.
    void handOver(const float* samples, uint32_t frames, uint32_t channels, double rate) const {
        std::array<float, kChunkFrames> left{}, right{};
        const uint32_t used = channels > 1 ? 2 : 1;
        const float* const planes[2] = {left.data(), right.data()};
        for (uint32_t at = 0; at < frames; at += kChunkFrames) {
            const uint32_t n = std::min(frames - at, kChunkFrames);
            if (samples) {
                const float* from = samples + size_t{at} * channels;
                for (uint32_t i = 0; i < n; ++i) {
                    left[i] = from[size_t{i} * channels];
                    if (used == 2) right[i] = from[size_t{i} * channels + 1];
                }
            }
            sink(context, planes, used, n, rate, 0.0);
        }
    }

    void run(std::promise<bool> started) {
        const HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        listen(std::move(started));
        if (SUCCEEDED(com)) CoUninitialize();
    }

    // Tells `started` whether it could begin; if so it goes on until `stop`.
    void listen(std::promise<bool> started) {
        ComPtr<IMMDeviceEnumerator> devices;
        Loopback loopback;
        if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&devices)))) {
            started.set_value(false);
            return;
        }
        // Without an output device, as with headphones that are still off, it
        // listens all the same: one is looked for at every check below. Not a
        // failure, for which the app would open the microphone instead.
        loopback.open(devices.Get());
        started.set_value(true);
        DWORD task = 0;
        const HANDLE priority = AvSetMmThreadCharacteristicsW(L"Audio", &task);

        Clock::time_point heard = Clock::now(), checked = heard;
        while (WaitForSingleObject(stop, kPollMilliseconds) == WAIT_TIMEOUT) {
            const Clock::time_point now = Clock::now();
            // Another output became the default, or this one came back.
            if (now - checked >= kDeviceCheck) {
                checked = now;
                if ((!loopback.isOpen() || Loopback::defaultOutput(devices.Get()) != loopback.output()) && loopback.open(devices.Get())) {
                    heard = now;   // the time without a device was no silence
                }
            }
            if (!loopback.isOpen()) continue;
            const bool there = loopback.read([&](const float* samples, uint32_t frames) {
                handOver(samples, frames, loopback.channels(), loopback.rate());
                heard = now;
            });
            if (!there) {
                loopback.close();   // and tried again at the next check
            } else if (now - heard > kQuiet) {
                const double seconds = std::min(std::chrono::duration<double>(now - heard).count(), kMostQuietSeconds);
                handOver(nullptr, static_cast<uint32_t>(seconds * loopback.rate()), loopback.channels(), loopback.rate());
                heard = now;
            }
        }
        if (priority) AvRevertMmThreadCharacteristics(priority);
    }
};

bool SystemAudioCapture::available() { return true; }

SystemAudioCapture::SystemAudioCapture(Sink sink, void* context) : _impl(std::make_unique<Impl>(sink, context)) {}
SystemAudioCapture::~SystemAudioCapture() { stop(); }

bool SystemAudioCapture::start() {
    if (_impl->thread.joinable()) return true;
    ResetEvent(_impl->stop);
    std::promise<bool> started;
    std::future<bool> begun = started.get_future();
    _impl->thread = std::thread([impl = _impl.get(), promise = std::move(started)]() mutable { impl->run(std::move(promise)); });
    if (begun.get()) return true;
    _impl->thread.join();
    return false;
}

void SystemAudioCapture::stop() {
    if (!_impl->thread.joinable()) return;
    SetEvent(_impl->stop);
    _impl->thread.join();
}

} // namespace kathos
