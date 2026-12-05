//
//  SpectrogramModule.h
//  kathos-spectrogram
//
//  The spectrogram as a module: what Kathos Spectrogram and Kathos Suite's spectrogram
//  panel both run.
//

#pragma once

#include <kathos/plugin/Module.h>
#include <kathos/spectrogram/SpectrogramSettings.h>

using SpectrogramModule = kathos::Module<kathos::spectrogram::SpectrogramSettings>;

// Audio history the editor needs. Each column reads a whole analysis window
// (up to 65536 frames) that ends a little behind the newest audio; the rest
// is headroom for long host buffers and a late display frame.
inline constexpr size_t kSpectrogramRingFrames = 262144;

inline SpectrogramModule makeSpectrogramModule(kathos::PluginBase& plugin, const kathos::AudioRing& ring) {
    return SpectrogramModule(plugin, ring, "Kathos Spectrogram", [](const kathos::spectrogram::SpectrogramSettings& settings) {
        return settings.sanitized();
    });
}
