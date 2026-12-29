//
//  Module.h
//  kathos-plugin-common
//
//  One analyzer as its editor sees it: the plugin it runs in (parameters,
//  source), the audio history it reads and its own settings. A plugin with
//  one analyzer has one module; Kathos Suite has one per panel, all reading the
//  same audio.
//

#pragma once

#include "kathos/plugin/PluginBase.h"

#include <kathos/core/AudioRing.h>
#include <kathos/core/PresetStore.h>
#include <kathos/core/StateCodec.h>

#include <functional>
#include <string>
#include <string_view>

namespace kathos {

template <class Settings>
class Module {
public:
    // Settings as the module keeps them: sanitized, with whatever the
    // analyzer derives from them.
    using Normalize = Settings (*)(const Settings&);

    // `name` is the name of the analyzer's own plugin ("Kathos Analyzer"): its
    // presets are the same in every plugin that has the analyzer.
    Module(PluginBase& plugin, const AudioRing& ring, const char* name, Normalize normalize)
        : _plugin(plugin), _ring(ring), _name(name), _normalize(normalize), _settings(normalize(Settings())) {}

    PluginBase& plugin() const { return _plugin; }
    const AudioRing& ring() const { return _ring; }
    double sampleRate() const { return _plugin.sampleRate(); }
    const char* name() const { return _name; }
    PresetStore presets() const { return PresetStore::forPlugin(_name); }

    // Main thread.
    const Settings& settings() const { return _settings; }
    // Main thread: the editor changed the settings.
    void setSettings(const Settings& settings) {
        _settings = _normalize(settings);
        _plugin.settingsEdited();
        if (onEdited) onEdited();
    }

    // Main thread. Called after every setSettings (not after decode): Kathos
    // Suite keeps settings that panels share in step with it.
    std::function<void()> onEdited;

    // Main thread. Settings to and from text (StateCodec); decode starts
    // from the defaults.
    std::string encode() const { return encodeSettings(_settings); }
    void decode(std::string_view text) {
        Settings s;
        decodeSettings(text, s);
        _settings = _normalize(s);
        ++_loads;
    }
    // Main thread. Counts the decodes: an editor tells by it whether what it
    // shows is older than a load.
    unsigned loads() const { return _loads; }

private:
    PluginBase& _plugin;
    const AudioRing& _ring;
    const char* _name;
    Normalize _normalize;
    Settings _settings;
    unsigned _loads = 0;
};

} // namespace kathos
