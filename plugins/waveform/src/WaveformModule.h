//
//  WaveformModule.h
//  kathos-waveform
//
//  The waveform as a module: what Kathos Waveform and Kathos Suite's waveform
//  panel both run.
//

#pragma once

#include <kathos/plugin/Module.h>
#include <kathos/waveform/WaveformSettings.h>

using WaveformModule = kathos::Module<kathos::waveform::WaveformSettings>;

// Audio history the editor needs. The columns trail the newest audio, by up to
// 0.4 s with long host buffers and by half the Spectrogram's window (32768
// frames at most) when lined up with one in Kathos Suite; the rest is headroom
// for a late display frame, also at 192 kHz.
inline constexpr size_t kWaveformRingFrames = 262144;

inline WaveformModule makeWaveformModule(kathos::PluginBase& plugin, const kathos::AudioRing& ring) {
    return WaveformModule(plugin, ring, "Kathos Waveform", [](const kathos::waveform::WaveformSettings& settings) {
        kathos::waveform::WaveformSettings s = settings.sanitized();
        // The colors decide which theme is shown, not the stored index.
        s.theme = kathos::waveform::themeMatching(s);
        return s;
    });
}
