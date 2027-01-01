//
//  PluginBase.cpp
//  kathos-plugin-common
//

#include "kathos/plugin/PluginBase.h"

#include "kathos/plugin/Platform.h"

#include <kathos/core/AudioRing.h>
#include <kathos/core/DenormalGuard.h>
#include <kathos/core/PassThrough.h>
#include <kathos/core/PresetStore.h>
#include <kathos/core/StateCodec.h>

#include <clapwrapper/standalone_features.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <string_view>
#include <vector>

namespace kathos {

namespace {
    constexpr clap_id kInputPortId = 0;
    constexpr clap_id kOutputPortId = 1;

    // host->name of clap-wrapper's standalone app.
    constexpr const char* kStandaloneHostName = "CLAP-Wrapper-As-Standalone";

    // What clap-wrapper's standalone app offers beyond its standalone features
    // (patches/clap-wrapper/0005): the app menu's Settings… opens the
    // plugin's settings window, which shows the app's settings too, and the
    // plugin shows or hides the title bar of the app's window.
    constexpr const char* kExtStandaloneSettings = "clap-wrapper.standalone-settings/1";
    struct StandaloneSettingsExtension {
        bool(CLAP_ABI* show)(const clap_plugin* plugin);
    };
    constexpr const char* kExtStandaloneWindow = "clap-wrapper.standalone-window/1";
    struct StandaloneWindowExtension {
        void(CLAP_ABI* set_title_bar_visible)(const clap_host* host, bool visible);
    };

    const clap_wrapper_standalone_features* featuresOf(const void* app) {
        return static_cast<const clap_wrapper_standalone_features*>(app);
    }

    // `name` as the device calls itself, or as saved up to 0.3.2: with its
    // manufacturer in front ("Maker: Name").
    bool isNameOf(const std::string& name, const std::string& device) {
        if (name == device) return true;
        const std::string tail = ": " + device;
        return !device.empty() && name.size() > tail.size() &&
               name.compare(name.size() - tail.size(), tail.size(), tail) == 0;
    }

    // State blob: magic, format version, payload size (all little endian),
    // then the payload. Version 1 had no payload. Version 2's payload is
    // StateCodec text: editor size, parameter values and every setting;
    // fields are added as new keys without a version change.
    constexpr std::array<uint8_t, 4> kStateMagic{'P', '3', '1', 'S'};
    constexpr uint32_t kStateVersion = 2;
    constexpr uint32_t kMaxStatePayload = 1u << 20;

    constexpr const char* kKeyEditorWidth = "editor_width";
    constexpr const char* kKeyEditorHeight = "editor_height";
    constexpr const char* kKeyFreeze = "param.freeze";
    constexpr const char* kKeyGainCentiDb = "param.gain_cdb";
    constexpr const char* kKeyFollowOutput = "delay.follow_output";
    constexpr const char* kKeyDelayOffset = "delay.offset_ms";
    constexpr const char* kKeySource = "standalone.source";
    constexpr const char* kKeyTitleBar = "standalone.title_bar";
    constexpr const char* kKeyKeepOnTop = "standalone.keep_on_top";
    // The app's input device, by Core Audio's UID and by name. Up to 0.3.2
    // only by name.
    constexpr const char* kKeyUseInput = "standalone.use_input";
    constexpr const char* kKeyInputId = "standalone.input_id";
    constexpr const char* kKeyInputDevice = "standalone.input_device";
    constexpr const char* kKeyInputChannel = "standalone.input_channel";
    constexpr const char* kKeyInputMono = "standalone.input_mono";
    // Only a rate chosen in the settings. "standalone.sample_rate" (to 0.3.1)
    // held whatever rate was in use, and set it on the device at the next
    // launch, for every app on the Mac: it is not read any more.
    constexpr const char* kKeyInputRate = "standalone.input_rate";

    // Editor gestures waiting for process() / flush().
    constexpr uint32_t kEditBegin = 1;
    constexpr uint32_t kEditValue = 2;
    constexpr uint32_t kEditEnd = 4;

    struct ParamDef {
        const char* name;
        double min, max, defaultValue;
        clap_param_info_flags flags;
    };
    constexpr ParamDef kParams[] = {
        {"Freeze", 0.0, 1.0, 0.0, CLAP_PARAM_IS_AUTOMATABLE | CLAP_PARAM_IS_STEPPED},
        {"Gain", PluginBase::kGainMinDb, PluginBase::kGainMaxDb, 0.0, CLAP_PARAM_IS_AUTOMATABLE},
    };
    static_assert(std::size(kParams) == PluginBase::kParamCount);

    // `text` is `word`, whatever its case.
    bool isWord(std::string_view text, std::string_view word) {
        return std::equal(text.begin(), text.end(), word.begin(), word.end(), [](char a, char b) {
            return std::tolower(static_cast<unsigned char>(a)) == b;
        });
    }

    void putU32(uint8_t* p, uint32_t v) {
        for (int i = 0; i < 4; ++i) p[i] = static_cast<uint8_t>(v >> (8 * i));
    }
    uint32_t getU32(const uint8_t* p) {
        uint32_t v = 0;
        for (int i = 0; i < 4; ++i) v |= uint32_t{p[i]} << (8 * i);
        return v;
    }

    // Streams may move fewer bytes than asked; loop until done.
    bool writeAll(const clap_ostream* s, const uint8_t* data, size_t size) {
        while (size > 0) {
            const int64_t n = s->write(s, data, size);
            if (n <= 0) return false;
            data += n;
            size -= static_cast<size_t>(n);
        }
        return true;
    }
    bool readAll(const clap_istream* s, uint8_t* data, size_t size) {
        while (size > 0) {
            const int64_t n = s->read(s, data, size);
            if (n <= 0) return false;
            data += n;
            size -= static_cast<size_t>(n);
        }
        return true;
    }
} // namespace

PluginBase::PluginBase(const clap_plugin_descriptor* desc, const clap_host* host) : _host(host) {
    _plugin.desc = desc;
    _plugin.plugin_data = this;
    _plugin.init = [](const clap_plugin* p) { return self(p)->init(); };
    _plugin.destroy = [](const clap_plugin* p) { self(p)->destroy(); };
    _plugin.activate = [](const clap_plugin* p, double sr, uint32_t minF, uint32_t maxF) {
        return self(p)->activate(sr, minF, maxF);
    };
    _plugin.deactivate = [](const clap_plugin* p) { self(p)->deactivate(); };
    _plugin.start_processing = [](const clap_plugin*) { return true; };
    _plugin.stop_processing = [](const clap_plugin*) {};
    _plugin.reset = [](const clap_plugin*) {};
    _plugin.process = [](const clap_plugin* p, const clap_process* proc) { return self(p)->process(proc); };
    _plugin.get_extension = [](const clap_plugin* p, const char* id) { return self(p)->getExtension(id); };
    _plugin.on_main_thread = [](const clap_plugin*) {};
    for (uint32_t i = 0; i < kParamCount; ++i) {
        _params[i].store(kParams[i].defaultValue);
        _pendingEdits[i].store(0);
    }
}

PluginBase::~PluginBase() = default;

PluginBase* PluginBase::self(const clap_plugin* plugin) {
    return static_cast<PluginBase*>(plugin->plugin_data);
}

bool PluginBase::init() {
    _standalone = _host->name != nullptr && std::strcmp(_host->name, kStandaloneHostName) == 0;
    if (_standalone) platform::appStarts(_plugin.desc->id);
    // The apps show what the computer is playing unless told otherwise. The
    // stream starts with the first activation or editor, after any saved
    // choice has been loaded.
    if (systemAudioAvailable()) _source.store(SourceSystemAudio);
    _hostParams = static_cast<const clap_host_params*>(_host->get_extension(_host, CLAP_EXT_PARAMS));
    _hostState = static_cast<const clap_host_state*>(_host->get_extension(_host, CLAP_EXT_STATE));
    _hostGui = static_cast<const clap_host_gui*>(_host->get_extension(_host, CLAP_EXT_GUI));
    if (_standalone) {
        _hostApp = _host->get_extension(_host, CLAP_WRAPPER_STANDALONE_FEATURES);
        if (platform::appsHideTitleBar()) _hostWindow = _host->get_extension(_host, kExtStandaloneWindow);
        // Before the app opens its audio, which it then does as asked here or
        // by the saved state.
        requestAudio();
    }
    // A new instance starts from the user's saved default, if any, at the
    // size saved with it. A project's own state replaces it right after.
    const std::string defaults = defaultSettings();
    decodeSettings(defaults);
    applyEditorSize(defaults);
    return true;
}

std::string PluginBase::defaultSettings() const {
    return PresetStore::forPlugin(name()).loadDefault().value_or(std::string());
}

void PluginBase::destroy() {
    // First, while the subclass analyze() writes to is still whole.
    _systemAudio.reset();
    delete this;
}

bool PluginBase::activate(double sampleRate, uint32_t minFrames, uint32_t maxFrames) {
    if (!onActivate(sampleRate, minFrames, maxFrames)) return false;
    _sampleRate.store(sampleRate, std::memory_order_relaxed);
    _active = true;
    updateSystemAudio();
    return true;
}

void PluginBase::deactivate() {
    _active = false;
    onDeactivate();
}

clap_process_status PluginBase::process(const clap_process* proc) {
    const DenormalGuard denormals;
    if (proc->in_events) handleInputEvents(proc->in_events);
    if (proc->out_events) emitEditorEvents(proc->out_events);
    const uint32_t frames = proc->frames_count;
    if (proc->audio_outputs_count == 0) return CLAP_PROCESS_CONTINUE;

    const clap_audio_buffer* in = proc->audio_inputs_count > 0 ? &proc->audio_inputs[0] : nullptr;
    clap_audio_buffer& out = proc->audio_outputs[0];
    if (out.data32 == nullptr) return CLAP_PROCESS_ERROR;

    const float* const* inData = in ? in->data32 : nullptr;
    uint32_t inCount = (in && inData) ? in->channel_count : 0;
    // An app passes nothing on, so this is for the analysis alone.
    const float* oneChannel = nullptr;
    if (const int mono = _monoChannel.load(std::memory_order_relaxed); mono != kBothChannels && inCount > 0) {
        oneChannel = inData[static_cast<uint32_t>(mono) < inCount ? mono : 0];
        inData = &oneChannel;
        inCount = 1;
    }
    // Before the pass-through: with in-place buffers a muted output would
    // otherwise silence the input too.
    if (inCount > 0) {
        _hostAnalysing.store(true);
        if (_source.load() == SourceInput && !_systemAnalysing.load()) {
            _analysisChannels.store(inCount == 1 ? 1 : 2, std::memory_order_relaxed);
            const double sampleRate = _sampleRate.load(std::memory_order_relaxed);
            updateDisplayDelay(sampleRate, 0.0);
            noteSong(proc->transport, sampleRate);
            analyze(inData, inCount, frames);
            if (renderingOffline()) analyzeOffline();
        }
        _hostAnalysing.store(false);
    }

    if (_standalone) {
        out.constant_mask = passThrough(nullptr, 0, out.data32, out.channel_count, frames, 0);
    } else {
        out.constant_mask = passThrough(inData, inCount, out.data32, out.channel_count, frames,
                                        in ? in->constant_mask : 0);
    }
    return CLAP_PROCESS_CONTINUE;
}

const void* PluginBase::getExtension(const char* id) {
    if (std::strcmp(id, CLAP_EXT_AUDIO_PORTS) == 0) return &s_audioPorts;
    if (std::strcmp(id, CLAP_EXT_CONFIGURABLE_AUDIO_PORTS) == 0) return &s_configurablePorts;
    if (std::strcmp(id, CLAP_EXT_LATENCY) == 0) return &s_latency;
    if (std::strcmp(id, CLAP_EXT_PARAMS) == 0) return &s_params;
    if (std::strcmp(id, CLAP_EXT_RENDER) == 0) return &s_render;
    if (std::strcmp(id, CLAP_EXT_STATE) == 0) return &s_state;
    if (std::strcmp(id, CLAP_EXT_GUI) == 0 && hasEditor()) return &s_gui;
    if (std::strcmp(id, kExtStandaloneSettings) == 0 && _standalone) {
        static const StandaloneSettingsExtension ext{
            [](const clap_plugin* p) { return self(p)->showAppSettings(); },
        };
        return &ext;
    }
    return extension(id);
}

#pragma mark - source

// Core Audio's IO thread.
void PluginBase::systemAudioSink(void* context, const float* const* channels, uint32_t channelCount, uint32_t frames,
                                 double sampleRate, double age) {
    auto* s = static_cast<PluginBase*>(context);
    s->_systemAnalysing.store(true);
    if (s->_source.load() == SourceSystemAudio && !s->_hostAnalysing.load()) {
        s->_systemRate.store(sampleRate, std::memory_order_relaxed);
        s->_analysisChannels.store(channelCount == 1 ? 1 : 2, std::memory_order_relaxed);
        s->updateDisplayDelay(sampleRate, age);
        s->analyze(channels, channelCount, frames);
    }
    s->_systemAnalysing.store(false);
}

void PluginBase::setInputSource(int source) {
    const int wanted = source == SourceSystemAudio && systemAudioAvailable() ? SourceSystemAudio : SourceInput;
    if (wanted == inputSource()) return;
    _source.store(wanted);
    updateSystemAudio();
    settingsEdited();
    requestAudio();
}

// Start or stop the system audio stream to match the source.
void PluginBase::updateSystemAudio() {
    if (inputSource() == SourceSystemAudio) {
        if (!_systemAudio) _systemAudio = std::make_unique<SystemAudioCapture>(&PluginBase::systemAudioSink, this);
        // Without the stream the app would show nothing: fall back to the input.
        if (!_systemAudio->start()) {
            _source.store(SourceInput);
            requestAudio();
        }
    }
    if (inputSource() != SourceSystemAudio && _systemAudio) {
        _systemAudio->stop();
        _systemRate.store(0.0, std::memory_order_relaxed);
    }
}

#pragma mark - song

void PluginBase::noteSong(const clap_event_transport* t, double sampleRate) {
    const AudioRing* ring = history();
    if (!ring) return;
    SongPoint now;
    now.frame = ring->written();
    constexpr uint32_t kNeeded = CLAP_TRANSPORT_IS_PLAYING | CLAP_TRANSPORT_HAS_TEMPO | CLAP_TRANSPORT_HAS_BEATS_TIMELINE;
    if (t && (t->flags & kNeeded) == kNeeded && t->tempo >= 1.0 && t->tempo <= 10000.0 && sampleRate > 0.0) {
        const auto beats = [](clap_beattime time) { return static_cast<double>(time) / static_cast<double>(CLAP_BEATTIME_FACTOR); };
        now.plays = true;
        now.beat = beats(t->song_pos_beats);
        now.beatsPerFrame = t->tempo / 60.0 / sampleRate;
        if ((t->flags & CLAP_TRANSPORT_HAS_TIME_SIGNATURE) && t->tsig_num > 0 && t->tsig_denom > 0) {
            now.beatsPerBar = 4.0 * t->tsig_num / t->tsig_denom;
            now.beatsPerLine = 4.0 / t->tsig_denom;
        }
        // Not every host tells where the bar began, nor every plugin format which
        // one it is: then as if the time signature had been this one all along.
        now.barStart = beats(t->bar_start);
        if (!(now.barStart <= now.beat + 0.01 && now.beat < now.barStart + now.beatsPerBar + 0.01)) {
            now.barStart = std::floor(now.beat / now.beatsPerBar) * now.beatsPerBar;
        }
        now.barNumber = 1 + (t->bar_number != 0 ? int64_t{t->bar_number} : std::llround(now.barStart / now.beatsPerBar));
    }
    _song.note(now);
}

#pragma mark - display delay

void PluginBase::updateDisplayDelay(double sampleRate, double age) {
    // In a host the plugin hears the audio before the output device does. The
    // apps get the system's from the tap, some time after it was mixed; what an
    // input device records has been heard already.
    double followed = 0.0;
    if (analysesOutput() && followsOutputLatency()) {
        // The age varies a little from block to block: the displays stay put.
        constexpr double kTolerance = 0.005;
        const double wanted = std::max(0.0, _outputLatency.seconds() - age);
        followed = _followedDelay.load(std::memory_order_relaxed);
        if (std::fabs(wanted - followed) > kTolerance) followed = wanted;
    }
    _followedDelay.store(followed, std::memory_order_relaxed);
    // Nobody listens to a bounce, and the meter has to have all of it.
    double delay = renderingOffline() ? 0.0 : std::clamp(followed + delayOffsetMs() / 1000.0, 0.0, kDisplayDelayMax);
    if (AudioRing* ring = history()) {
        const auto wanted = static_cast<uint64_t>(std::llround(delay * sampleRate));
        // At the highest sample rates the ring is too short for the longest delays:
        // the settings show the one there is.
        const uint64_t frames = ring->setReadDelay(wanted);
        if (frames < wanted) delay = static_cast<double>(frames) / sampleRate;
    }
    _displayDelay.store(delay, std::memory_order_relaxed);
}

void PluginBase::setFollowsOutputLatency(bool follow) {
    if (follow == followsOutputLatency()) return;
    _followOutput.store(follow, std::memory_order_relaxed);
    settingsEdited();
}

void PluginBase::setDelayOffsetMs(int milliseconds) {
    // The picture cannot come before the audio: less than what the output
    // device takes would change nothing here, and be wrong where it takes longer.
    const int followed = correctsOutput() ? static_cast<int>(_outputLatency.seconds() * 1000.0) : 0;
    milliseconds = std::clamp(milliseconds, -std::min(followed, kDelayOffsetMaxMs), kDelayOffsetMaxMs);
    if (milliseconds == delayOffsetMs()) return;
    if (correctsOutput()) {
        _outputLatency.setCorrectionMs(milliseconds);
        return;
    }
    _delayOffsetMs.store(milliseconds, std::memory_order_relaxed);
    settingsEdited();
}

#pragma mark - app

// The app opens the input device only while that is the source, and never an
// output, as it is muted there. With system audio as the source it then has
// no device open, the microphone stays closed and its indicator off. The app
// does it after this returns.
void PluginBase::requestAudio() {
    const auto* app = featuresOf(_hostApp);
    if (!app) return;
    clap_wrapper_standalone_audio_config config{};
    std::string input;
    int mono = kBothChannels;
    if (inputSource() == SourceInput && _chosenInput.used) {
        const std::vector<AudioDevice> inputs = listInputs();
        if (const AudioDevice* d = chosenDevice(inputs)) {
            input = d->id;
            config.sample_rate = static_cast<uint32_t>(_chosenInput.sampleRate);
            // The app opens pairs, and a last odd channel alone.
            const InputChannels read = channelsOf(*d, true);
            config.input_first_channel = read.first & ~1u;
            if (read.mono) mono = static_cast<int>(read.first & 1u);
            config.input_id = input.c_str();
        } else if (_chosenInput.name.empty()) {
            config.input_id = input.c_str();   // empty: the system's default input
            const auto it = std::find_if(inputs.begin(), inputs.end(), [](const auto& i) { return i.isDefault; });
            if (it != inputs.end() && channelsOf(*it, false).mono) mono = 0;
        }
        // Nothing in place of a chosen device that is not connected: the
        // default can be the microphone of a Bluetooth headset, whose playback
        // drops to call quality while it is open.
    }
    _monoChannel.store(mono, std::memory_order_relaxed);
    app->request_audio_config(_host, &config);
}

// The first two where the device does not have the ones chosen. One without
// another beside it is read alone.
PluginBase::InputChannels PluginBase::channelsOf(const AudioDevice& device, bool chosen) const {
    InputChannels c;
    if (chosen && _chosenInput.firstChannel < device.channels) c = {_chosenInput.firstChannel, _chosenInput.mono};
    if (c.first + 1 == device.channels) c.mono = true;
    return c;
}

std::vector<PluginBase::AudioDevice> PluginBase::listInputs() const {
    std::vector<AudioDevice> out;
    const auto* app = featuresOf(_hostApp);
    if (!app) return out;
    const uint32_t count = app->count_endpoints(_host, CLAP_WRAPPER_STANDALONE_AUDIO_INPUT);
    for (uint32_t i = 0; i < count; ++i) {
        clap_wrapper_standalone_endpoint d{};
        if (!app->get_endpoint(_host, CLAP_WRAPPER_STANDALONE_AUDIO_INPUT, i, &d)) continue;
        out.push_back({d.id, d.name, {}, d.channel_count, (d.flags & CLAP_WRAPPER_STANDALONE_IS_BOUND) != 0,
                       (d.flags & CLAP_WRAPPER_STANDALONE_IS_DEFAULT) != 0});
    }
    return out;
}

std::vector<PluginBase::AudioDevice> PluginBase::audioInputs() const {
    std::vector<AudioDevice> out = listInputs();
    const auto* app = featuresOf(_hostApp);
    for (AudioDevice& d : out) {
        const uint32_t rates = app->count_sample_rates(_host, nullptr, d.id.c_str());
        for (uint32_t i = 0; i < rates; ++i) d.sampleRates.push_back(app->get_sample_rate(_host, i));
    }
    return out;
}

// The device chosen, among `inputs`; null when none was, or it is not connected.
const PluginBase::AudioDevice* PluginBase::chosenDevice(const std::vector<AudioDevice>& inputs) const {
    const auto find = [&inputs](auto matches) -> const AudioDevice* {
        const auto it = std::find_if(inputs.begin(), inputs.end(), matches);
        return it == inputs.end() ? nullptr : &*it;
    };
    if (!_chosenInput.id.empty()) {
        if (const AudioDevice* d = find([this](const auto& i) { return i.id == _chosenInput.id; })) return d;
    }
    if (_chosenInput.name.empty()) return nullptr;
    return find([this](const auto& i) { return isNameOf(_chosenInput.name, i.name); });
}

// The device open; null for none.
const PluginBase::AudioDevice* PluginBase::openDevice(const std::vector<AudioDevice>& inputs) {
    const auto it = std::find_if(inputs.begin(), inputs.end(), [](const auto& d) { return d.inUse; });
    return it == inputs.end() ? nullptr : &*it;
}

// The app listens to an input, and is not about to open another.
bool PluginBase::inputSettled() const { return inputSource() == SourceInput && !audioRequestPending(); }

PluginBase::AudioSetup PluginBase::audioSetup() const {
    AudioSetup s;
    s.useInput = _chosenInput.used;
    const std::vector<AudioDevice> inputs = listInputs();
    const AudioDevice* chosen = chosenDevice(inputs);
    // The device chosen can be connected and not in use: it came back after
    // the app started without it, or lost it.
    const AudioDevice* shown = chosen;
    if (inputSettled()) {
        shown = openDevice(inputs);
    } else if (!shown && _chosenInput.name.empty()) {
        const auto it = std::find_if(inputs.begin(), inputs.end(), [](const auto& d) { return d.isDefault; });
        if (it != inputs.end()) shown = &*it;
    }
    if (!shown) return s;
    s.inputId = shown->id;
    if (shown == chosen) s.sampleRate = _chosenInput.sampleRate;
    const InputChannels read = channelsOf(*shown, shown == chosen);
    s.inputFirstChannel = read.first;
    s.inputMono = read.mono;
    return s;
}

std::string PluginBase::audioInputNotice() const {
    if (!_hostApp || !_chosenInput.used || _chosenInput.name.empty() || !inputSettled()) return {};
    const std::vector<AudioDevice> inputs = listInputs();
    const AudioDevice* chosen = chosenDevice(inputs);
    if (!chosen) return _chosenInput.name + " is not connected.";
    if (chosen == openDevice(inputs)) return {};
    return chosen->name + " is connected but not in use. Choose it to listen to it.";
}

std::string PluginBase::missingAudioInput() const {
    if (!_hostApp || !_chosenInput.used || _chosenInput.name.empty() || inputSource() != SourceInput) return {};
    return chosenDevice(listInputs()) ? std::string{} : _chosenInput.name;
}

uint32_t PluginBase::audioSampleRate() const {
    const auto* app = featuresOf(_hostApp);
    clap_wrapper_standalone_audio_status status{};
    return app && app->get_audio_status(_host, &status) && status.running ? status.sample_rate : 0;
}

bool PluginBase::audioRequestPending() const {
    const auto* app = featuresOf(_hostApp);
    clap_wrapper_standalone_audio_status status{};
    return app && app->get_audio_status(_host, &status) && status.request_pending;
}

PluginBase::AudioSetup PluginBase::audioSetupOn(const AudioDevice& input) const {
    AudioSetup s;
    s.useInput = true;
    s.inputId = input.id;
    const bool chosen = _chosenInput.id.empty() ? isNameOf(_chosenInput.name, input.name) : _chosenInput.id == input.id;
    if (chosen) s.sampleRate = _chosenInput.sampleRate;
    const InputChannels read = channelsOf(input, chosen);
    s.inputFirstChannel = read.first;
    s.inputMono = read.mono;
    return s;
}

void PluginBase::setAudioSetup(const AudioSetup& setup) {
    if (!_hostApp) return;
    // None keeps the device, for when an input is wanted again.
    if (setup.useInput && !setup.inputId.empty()) {
        const std::vector<AudioDevice> inputs = listInputs();
        const auto d = std::find_if(inputs.begin(), inputs.end(), [&setup](const auto& i) { return i.id == setup.inputId; });
        if (d == inputs.end()) return;   // gone since it was listed
        _chosenInput = {true, d->id, d->name, setup.inputFirstChannel, setup.inputMono, setup.sampleRate};
    } else if (setup.useInput) {
        _chosenInput = {};
    } else {
        _chosenInput.used = false;
    }
    settingsEdited();
    requestAudio();
}

void PluginBase::saveAudioSetup(StateWriter& w) const {
    w.put(kKeyUseInput, _chosenInput.used ? 1 : 0);
    if (_chosenInput.name.empty()) return;   // the system's default
    if (!_chosenInput.id.empty()) w.putString(kKeyInputId, _chosenInput.id);
    w.putString(kKeyInputDevice, _chosenInput.name);
    w.put(kKeyInputChannel, _chosenInput.firstChannel);
    if (_chosenInput.mono) w.put(kKeyInputMono, 1);
    if (_chosenInput.sampleRate > 0) w.put(kKeyInputRate, _chosenInput.sampleRate);
}

// Also while the app starts, before it opens its audio. A device that is not
// connected stays the one chosen; no other is opened in its place.
void PluginBase::loadAudioSetup(const StateReader& r) {
    int64_t v = 0;
    _chosenInput = {};
    _chosenInput.used = !(r.get(kKeyUseInput, v) && v == 0);
    if (r.getString(kKeyInputDevice, _chosenInput.name)) {
        r.getString(kKeyInputId, _chosenInput.id);
        if (r.get(kKeyInputChannel, v) && v >= 0 && v < 1024) _chosenInput.firstChannel = static_cast<uint32_t>(v);
        _chosenInput.mono = r.get(kKeyInputMono, v) && v == 1;
        if (r.get(kKeyInputRate, v) && v > 0 && v <= 1'000'000) _chosenInput.sampleRate = static_cast<int32_t>(v);
        // From a state up to 0.3.2: by its ID from now on.
        const std::vector<AudioDevice> inputs = listInputs();
        if (const AudioDevice* d = chosenDevice(inputs)) {
            _chosenInput.id = d->id;
            _chosenInput.name = d->name;
        }
    }
    requestAudio();
}

void PluginBase::setTitleBarVisible(bool visible) {
    const auto* window = static_cast<const StandaloneWindowExtension*>(_hostWindow);
    if (!window || visible == _titleBarVisible) return;
    _titleBarVisible = visible;
    window->set_title_bar_visible(_host, visible);
    settingsEdited();
}

void PluginBase::setKeepOnTop(bool onTop) {
    if (!hasAppSettings() || onTop == _keepOnTop) return;
    _keepOnTop = onTop;
    if (_appSettings) _appSettings->applyWindow();
    settingsEdited();
}

void PluginBase::reloadAppSettings() {
    if (_appSettings) _appSettings->reload();
}

bool PluginBase::showAppSettings() {
    if (!_appSettings) return false;
    _appSettings->show();
    return true;
}

#pragma mark - audio ports

uint32_t PluginBase::portCount(bool) const { return 1; }

bool PluginBase::portInfo(uint32_t index, bool isInput, clap_audio_port_info* info) const {
    if (index != 0) return false;
    const uint32_t channels = isInput ? _inChannels : _outChannels;
    info->id = isInput ? kInputPortId : kOutputPortId;
    std::snprintf(info->name, sizeof(info->name), "%s", isInput ? "Main In" : "Main Out");
    info->flags = CLAP_AUDIO_PORT_IS_MAIN;
    info->channel_count = channels;
    info->port_type = channels == 1 ? CLAP_PORT_MONO : CLAP_PORT_STEREO;
    info->in_place_pair = _inChannels == _outChannels ? (isInput ? kOutputPortId : kInputPortId) : CLAP_INVALID_ID;
    return true;
}

// Accepted layouts: mono -> mono, stereo -> stereo, mono -> stereo (the input
// is duplicated). Stereo -> mono is refused: it would change the audio.
bool PluginBase::canApplyConfiguration(const clap_audio_port_configuration_request* requests, uint32_t count,
                                       uint32_t& inChannels, uint32_t& outChannels) const {
    if (_active) return false;
    inChannels = _inChannels;
    outChannels = _outChannels;
    for (uint32_t i = 0; i < count; ++i) {
        const auto& r = requests[i];
        if (r.port_index != 0) return false;
        if (r.channel_count != 1 && r.channel_count != 2) return false;
        (r.is_input ? inChannels : outChannels) = r.channel_count;
    }
    return inChannels <= outChannels;
}

const clap_plugin_audio_ports PluginBase::s_audioPorts{
    [](const clap_plugin* p, bool isInput) { return self(p)->portCount(isInput); },
    [](const clap_plugin* p, uint32_t index, bool isInput, clap_audio_port_info* info) {
        return self(p)->portInfo(index, isInput, info);
    },
};

const clap_plugin_configurable_audio_ports PluginBase::s_configurablePorts{
    [](const clap_plugin* p, const clap_audio_port_configuration_request* req, uint32_t count) {
        uint32_t in = 0, out = 0;
        return self(p)->canApplyConfiguration(req, count, in, out);
    },
    [](const clap_plugin* p, const clap_audio_port_configuration_request* req, uint32_t count) {
        PluginBase* s = self(p);
        uint32_t in = 0, out = 0;
        if (!s->canApplyConfiguration(req, count, in, out)) return false;
        s->_inChannels = in;
        s->_outChannels = out;
        return true;
    },
};

const clap_plugin_latency PluginBase::s_latency{
    [](const clap_plugin*) -> uint32_t { return 0; },
};

#pragma mark - render

bool PluginBase::setRenderMode(clap_plugin_render_mode mode) {
    if (mode != CLAP_RENDER_REALTIME && mode != CLAP_RENDER_OFFLINE) return false;
    // The apps only ever play live.
    if (_standalone && mode == CLAP_RENDER_OFFLINE) return false;
    _offline.store(mode == CLAP_RENDER_OFFLINE, std::memory_order_relaxed);
    return true;
}

const clap_plugin_render PluginBase::s_render{
    [](const clap_plugin*) { return false; },
    [](const clap_plugin* p, clap_plugin_render_mode mode) { return self(p)->setRenderMode(mode); },
};

#pragma mark - params

double PluginBase::paramValue(clap_id id) const {
    return id < kParamCount ? _params[id].load(std::memory_order_relaxed) : 0.0;
}

float PluginBase::analysisGain() const {
    return static_cast<float>(std::pow(10.0, paramValue(kParamGain) / 20.0));
}

bool PluginBase::paramInfo(uint32_t index, clap_param_info* info) const {
    if (index >= kParamCount) return false;
    const ParamDef& d = kParams[index];
    *info = clap_param_info{};
    info->id = index;
    info->flags = d.flags;
    info->cookie = nullptr;
    std::snprintf(info->name, sizeof(info->name), "%s", d.name);
    info->module[0] = '\0';
    info->min_value = d.min;
    info->max_value = d.max;
    info->default_value = d.defaultValue;
    return true;
}

bool PluginBase::paramValueToText(clap_id id, double value, char* out, uint32_t size) const {
    if (id >= kParamCount || size == 0) return false;
    if (id == kParamFreeze) std::snprintf(out, size, "%s", value >= 0.5 ? "On" : "Off");
    else std::snprintf(out, size, "%+.1f dB", value);
    return true;
}

bool PluginBase::paramTextToValue(clap_id id, const char* text, double* value) const {
    if (id >= kParamCount || text == nullptr) return false;
    if (id == kParamFreeze) {
        if (isWord(text, "on")) { *value = 1.0; return true; }
        if (isWord(text, "off")) { *value = 0.0; return true; }
    }
    char* end = nullptr;
    const double v = std::strtod(text, &end);
    if (end == text || std::isnan(v)) return false;
    *value = std::clamp(v, kParams[id].min, kParams[id].max);
    if (id == kParamFreeze) *value = *value >= 0.5 ? 1.0 : 0.0;
    return true;
}

// Audio thread or [main-thread] flush: no allocation.
void PluginBase::handleInputEvents(const clap_input_events* in) {
    const uint32_t count = in->size(in);
    for (uint32_t i = 0; i < count; ++i) {
        const clap_event_header* h = in->get(in, i);
        if (h->space_id != CLAP_CORE_EVENT_SPACE_ID || h->type != CLAP_EVENT_PARAM_VALUE) continue;
        const auto* ev = reinterpret_cast<const clap_event_param_value*>(h);
        if (ev->param_id >= kParamCount) continue;
        if (std::isnan(ev->value)) continue;   // clamp() lets it through
        const ParamDef& d = kParams[ev->param_id];
        _params[ev->param_id].store(std::clamp(ev->value, d.min, d.max), std::memory_order_relaxed);
    }
}

void PluginBase::emitEditorEvents(const clap_output_events* out) {
    for (clap_id id = 0; id < kParamCount; ++id) {
        const uint32_t edits = _pendingEdits[id].exchange(0, std::memory_order_acq_rel);
        if (edits == 0) continue;
        const auto gesture = [&](uint16_t type) {
            clap_event_param_gesture ev{};
            ev.header = {sizeof(ev), 0, CLAP_CORE_EVENT_SPACE_ID, type, 0};
            ev.param_id = id;
            out->try_push(out, &ev.header);
        };
        if (edits & kEditBegin) gesture(CLAP_EVENT_PARAM_GESTURE_BEGIN);
        if (edits & kEditValue) {
            clap_event_param_value ev{};
            ev.header = {sizeof(ev), 0, CLAP_CORE_EVENT_SPACE_ID, CLAP_EVENT_PARAM_VALUE, 0};
            ev.param_id = id;
            ev.cookie = nullptr;
            ev.note_id = -1;
            ev.port_index = -1;
            ev.channel = -1;
            ev.key = -1;
            ev.value = paramValue(id);
            out->try_push(out, &ev.header);
        }
        if (edits & kEditEnd) gesture(CLAP_EVENT_PARAM_GESTURE_END);
    }
}

void PluginBase::beginParamEdit(clap_id id) {
    if (id >= kParamCount) return;
    _pendingEdits[id].fetch_or(kEditBegin, std::memory_order_acq_rel);
    if (_hostParams) _hostParams->request_flush(_host);
}

void PluginBase::setParamFromEditor(clap_id id, double value) {
    if (id >= kParamCount) return;
    const ParamDef& d = kParams[id];
    _params[id].store(std::clamp(value, d.min, d.max), std::memory_order_relaxed);
    _pendingEdits[id].fetch_or(kEditValue, std::memory_order_acq_rel);
    if (_hostParams) _hostParams->request_flush(_host);
}

void PluginBase::endParamEdit(clap_id id) {
    if (id >= kParamCount) return;
    _pendingEdits[id].fetch_or(kEditEnd, std::memory_order_acq_rel);
    if (_hostParams) _hostParams->request_flush(_host);
}

const clap_plugin_params PluginBase::s_params{
    [](const clap_plugin*) -> uint32_t { return kParamCount; },
    [](const clap_plugin* p, uint32_t index, clap_param_info* info) { return self(p)->paramInfo(index, info); },
    [](const clap_plugin* p, clap_id id, double* value) {
        if (id >= kParamCount) return false;
        *value = self(p)->paramValue(id);
        return true;
    },
    [](const clap_plugin* p, clap_id id, double value, char* out, uint32_t size) {
        return self(p)->paramValueToText(id, value, out, size);
    },
    [](const clap_plugin* p, clap_id id, const char* text, double* value) {
        return self(p)->paramTextToValue(id, text, value);
    },
    [](const clap_plugin* p, const clap_input_events* in, const clap_output_events* out) {
        PluginBase* s = self(p);
        if (in) s->handleInputEvents(in);
        if (out) s->emitEditorEvents(out);
    },
};

#pragma mark - settings

void PluginBase::settingsEdited() {
    if (_hostState) _hostState->mark_dirty(_host);
}

bool PluginBase::requestEditorResize(uint32_t width, uint32_t height) {
    clampEditorSize(width, height);
    const uint32_t hostWidth = hostLength(width), hostHeight = hostLength(height);
    if (hostWidth == hostLength(_editorWidth) && hostHeight == hostLength(_editorHeight)) return true;
    return requestHostSize(hostWidth, hostHeight);
}

bool PluginBase::requestHostSize(uint32_t width, uint32_t height) {
    if (!_hostGui || !_hostGui->request_resize(_host, width, height)) return false;
    // The host need not call set_size after accepting (CLAP gui.h).
    guiSetSize(width, height);
    return true;
}

std::string PluginBase::editorSizeText() const {
    if (_editorWidth <= 0 || _editorHeight <= 0) return {};
    return editorSizeText(wholePoints(_editorWidth), wholePoints(_editorHeight));
}

std::string PluginBase::editorSizeText(uint32_t width, uint32_t height) {
    StateWriter w;
    w.put(kKeyEditorWidth, width);
    w.put(kKeyEditorHeight, height);
    return w.text();
}

void PluginBase::applyEditorSize(std::string_view text, uint32_t maxWidth, uint32_t maxHeight) {
    const StateReader r(text);
    int64_t w = 0, h = 0;
    if (!r.get(kKeyEditorWidth, w) || !r.get(kKeyEditorHeight, h)) return;
    if (w <= 0 || h <= 0 || w >= 100000 || h >= 100000) return;
    uint32_t width = static_cast<uint32_t>(w), height = static_cast<uint32_t>(h);
    if (maxWidth > 0) width = std::min(width, maxWidth);
    if (maxHeight > 0) height = std::min(height, maxHeight);
    if (_editor) {
        requestEditorResize(width, height);
    } else {
        clampEditorSize(width, height);
        _editorWidth = width;
        _editorHeight = height;
    }
}

#pragma mark - state

bool PluginBase::saveState(const clap_ostream* stream) {
    StateWriter w;
    if (_editorWidth > 0 && _editorHeight > 0) {
        w.put(kKeyEditorWidth, wholePoints(_editorWidth));
        w.put(kKeyEditorHeight, wholePoints(_editorHeight));
    }
    w.put(kKeyFreeze, frozen() ? 1 : 0);
    w.put(kKeyGainCentiDb, std::lround(paramValue(kParamGain) * 100.0));
    w.put(kKeyFollowOutput, followsOutputLatency() ? 1 : 0);
    w.put(kKeyDelayOffset, _delayOffsetMs.load(std::memory_order_relaxed));
    if (_standalone) w.put(kKeySource, inputSource());
    if (hasAppSettings()) {
        w.put(kKeyTitleBar, _titleBarVisible ? 1 : 0);
        w.put(kKeyKeepOnTop, _keepOnTop ? 1 : 0);
        saveAudioSetup(w);
    }
    const std::string payload = w.text() + encodeSettings();
    if (payload.size() > kMaxStatePayload) return false;

    std::array<uint8_t, 12> header{};
    std::copy(kStateMagic.begin(), kStateMagic.end(), header.begin());
    putU32(header.data() + 4, kStateVersion);
    putU32(header.data() + 8, static_cast<uint32_t>(payload.size()));
    return writeAll(stream, header.data(), header.size()) &&
           writeAll(stream, reinterpret_cast<const uint8_t*>(payload.data()), payload.size());
}

bool PluginBase::loadState(const clap_istream* stream) {
    std::array<uint8_t, 12> header{};
    if (!readAll(stream, header.data(), header.size())) return false;
    if (!std::equal(kStateMagic.begin(), kStateMagic.end(), header.begin())) return false;
    const uint32_t version = getU32(header.data() + 4);
    const uint32_t payload = getU32(header.data() + 8);
    if (version == 0 || version > kStateVersion) return false;
    if (payload > kMaxStatePayload) return false;
    if (version == 1 && payload != 0) return false;

    std::vector<uint8_t> bytes(payload);
    if (payload > 0 && !readAll(stream, bytes.data(), bytes.size())) return false;
    const std::string_view text(reinterpret_cast<const char*>(bytes.data()), bytes.size());
    const StateReader r(text);

    // Parameters: missing ones return to their defaults.
    int64_t v = 0;
    _params[kParamFreeze].store(r.get(kKeyFreeze, v) && v == 1 ? 1.0 : 0.0);
    const double gain = r.get(kKeyGainCentiDb, v) ? static_cast<double>(v) / 100.0 : 0.0;
    _params[kParamGain].store(std::clamp(gain, kGainMinDb, kGainMaxDb));
    if (_hostParams) _hostParams->rescan(_host, CLAP_PARAM_RESCAN_VALUES);

    int64_t w = 0, h = 0;
    if (r.get(kKeyEditorWidth, w) && r.get(kKeyEditorHeight, h) && w > 0 && h > 0 && w < 100000 && h < 100000) {
        uint32_t width = static_cast<uint32_t>(w), height = static_cast<uint32_t>(h);
        clampEditorSize(width, height);
        // An open editor keeps its size when the host refuses the new one.
        if (_editor) {
            requestEditorResize(width, height);
        } else {
            _editorWidth = width;
            _editorHeight = height;
        }
    }

    // Followed unless the state says otherwise.
    _followOutput.store(!(r.get(kKeyFollowOutput, v) && v == 0), std::memory_order_relaxed);
    const int64_t offset = r.get(kKeyDelayOffset, v) ? v : 0;
    _delayOffsetMs.store(static_cast<int>(std::clamp<int64_t>(offset, -kDelayOffsetMaxMs, kDelayOffsetMaxMs)),
                         std::memory_order_relaxed);

    if (r.get(kKeySource, v)) setInputSource(static_cast<int>(v));
    // Shown unless the state says otherwise.
    setTitleBarVisible(!(r.get(kKeyTitleBar, v) && v == 0));
    // Off unless the state says otherwise; the window follows in reload().
    if (hasAppSettings()) _keepOnTop = r.get(kKeyKeepOnTop, v) && v == 1;
    if (hasAppSettings()) loadAudioSetup(r);

    decodeSettings(text);
    if (_editor) _editor->settingsChanged();
    if (_appSettings) _appSettings->reload();
    return true;
}

const clap_plugin_state PluginBase::s_state{
    [](const clap_plugin* p, const clap_ostream* s) { return self(p)->saveState(s); },
    [](const clap_plugin* p, const clap_istream* s) { return self(p)->loadState(s); },
};

#pragma mark - gui

bool PluginBase::guiCreate(const char* api, bool isFloating) {
    if (isFloating || std::strcmp(api, platform::windowApi()) != 0 || _editor) return false;
    if (!_hostSetScale) _scale = platform::systemScale();
    if (_editorWidth <= 0 || _editorHeight <= 0) {
        const EditorSizeLimits limits = editorSizeLimits();
        _editorWidth = limits.defaultWidth;
        _editorHeight = limits.defaultHeight;
    }
    _editor = createEditor(wholePoints(_editorWidth), wholePoints(_editorHeight));
    if (_editor) _editor->setScale(_scale);
    if (_editor) _outputLatency.watch(_standalone ? OutputLatency::Of::System : OutputLatency::Of::Host);
    // The apps' General tab; Kathos Suite has one in a host too, for the values
    // its panels share.
    if (_editor && (_standalone || hasPanels())) _appSettings = makeAppSettings(*this, *_editor);
    // The app may show its editor before (or without) starting an audio device.
    updateSystemAudio();
    return _editor != nullptr;
}

void PluginBase::guiDestroy() {
    // The page first, while the window it is in is still there.
    _appSettings.reset();
    _editor.reset();
    _outputLatency.stop();
    _editorAttached = false;
}

uint32_t PluginBase::wholePoints(double length) { return static_cast<uint32_t>(std::lround(length)); }

uint32_t PluginBase::hostLength(double points) const { return static_cast<uint32_t>(std::lround(points * _scale)); }

void PluginBase::clampEditorSize(uint32_t& width, uint32_t& height) const {
    const EditorSizeLimits limits = editorSizeLimits();
    width = std::clamp(width, limits.minWidth, limits.maxWidth);
    height = std::clamp(height, limits.minHeight, limits.maxHeight);
}

void PluginBase::guiClampSize(uint32_t& width, uint32_t& height) const {
    const EditorSizeLimits limits = editorSizeLimits();
    width = std::clamp(width, hostLength(limits.minWidth), hostLength(limits.maxWidth));
    height = std::clamp(height, hostLength(limits.minHeight), hostLength(limits.maxHeight));
}

bool PluginBase::guiSetSize(uint32_t width, uint32_t height) {
    guiClampSize(width, height);
    _editorWidth = width / _scale;
    _editorHeight = height / _scale;
    if (_editor) _editor->setSize(_editorWidth, _editorHeight);
    return true;
}

// Declined where hosts size editors in points, as the CLAP spec asks.
bool PluginBase::guiSetScale(double scale) {
    if (!platform::editorsSizedInPixels() || !(scale >= 0.25 && scale <= 16.0)) return false;
    _hostSetScale = true;
    if (scale == _scale) return true;
    _scale = scale;
    if (!_editor) return true;
    _editor->setScale(scale);
    // As many points as before. Until the editor is in its window the host has
    // yet to ask for its size.
    if (_editorAttached) requestHostSize(hostLength(_editorWidth), hostLength(_editorHeight));
    return true;
}

const clap_plugin_gui PluginBase::s_gui{
    [](const clap_plugin*, const char* api, bool isFloating) {
        return !isFloating && std::strcmp(api, platform::windowApi()) == 0;
    },
    [](const clap_plugin*, const char** api, bool* isFloating) {
        *api = platform::windowApi();
        *isFloating = false;
        return true;
    },
    [](const clap_plugin* p, const char* api, bool isFloating) { return self(p)->guiCreate(api, isFloating); },
    [](const clap_plugin* p) { self(p)->guiDestroy(); },
    [](const clap_plugin* p, double scale) { return self(p)->guiSetScale(scale); },
    [](const clap_plugin* p, uint32_t* width, uint32_t* height) {
        const PluginBase* s = self(p);
        const EditorSizeLimits limits = s->editorSizeLimits();
        const bool known = s->_editorWidth > 0;
        *width = s->hostLength(known ? s->_editorWidth : limits.defaultWidth);
        *height = s->hostLength(known ? s->_editorHeight : limits.defaultHeight);
        return true;
    },
    [](const clap_plugin*) { return true; },
    [](const clap_plugin*, clap_gui_resize_hints* hints) {
        hints->can_resize_horizontally = true;
        hints->can_resize_vertically = true;
        hints->preserve_aspect_ratio = false;
        hints->aspect_ratio_width = 1;
        hints->aspect_ratio_height = 1;
        return true;
    },
    [](const clap_plugin* p, uint32_t* width, uint32_t* height) {
        self(p)->guiClampSize(*width, *height);
        return true;
    },
    [](const clap_plugin* p, uint32_t width, uint32_t height) { return self(p)->guiSetSize(width, height); },
    [](const clap_plugin* p, const clap_window* window) {
        PluginBase* s = self(p);
        if (!s->_editor || std::strcmp(window->api, platform::windowApi()) != 0) return false;
        s->_editorAttached = s->_editor->attach(window->ptr);
        return s->_editorAttached;
    },
    [](const clap_plugin*, const clap_window*) { return false; },
    [](const clap_plugin*, const char*) {},
    [](const clap_plugin* p) {
        PluginBase* s = self(p);
        if (s->_editor) s->_editor->setVisible(true);
        return s->_editor != nullptr;
    },
    [](const clap_plugin* p) {
        PluginBase* s = self(p);
        if (s->_editor) s->_editor->setVisible(false);
        return s->_editor != nullptr;
    },
};

} // namespace kathos
