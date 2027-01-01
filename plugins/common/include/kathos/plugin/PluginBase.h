//
//  PluginBase.h
//  kathos-plugin-common
//
//  CLAP plugin shell shared by the Kathos plugins: one main audio
//  port pair (mono or stereo), audio passed through untouched with zero
//  latency, two parameters (Freeze, Gain), a versioned state blob holding
//  the settings, and a resizable editor. Subclasses add analysis, their
//  settings and the editor's contents.
//
//  In the standalone apps the analysis can take what the computer is playing
//  (SystemAudio.h) instead of the input device the app opened.
//

#pragma once

#include "kathos/plugin/AppSettings.h"
#include "kathos/plugin/Editor.h"
#include "kathos/plugin/OutputLatency.h"
#include "kathos/plugin/SystemAudio.h"

#include <kathos/core/SongTimeline.h>

#include <clap/clap.h>

#include <atomic>
#include <cstdint>
#include <cstring>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace kathos {

class AudioRing;
class StateReader;
class StateWriter;

class PluginBase {
public:
    PluginBase(const clap_plugin_descriptor* desc, const clap_host* host);
    virtual ~PluginBase();
    PluginBase(const PluginBase&) = delete;
    PluginBase& operator=(const PluginBase&) = delete;

    const clap_plugin* clapPlugin() const { return &_plugin; }

    // --- Parameters ---
    //
    // Both act on the analysis only; the audio always passes through
    // untouched. Values are read by the editor on the main thread.
    enum ParamId : clap_id {
        kParamFreeze = 0,   // 0 / 1: the display holds still
        kParamGain = 1,     // dB added to the signal before analysis
        kParamCount = 2,
    };
    static constexpr double kGainMinDb = -24.0;
    static constexpr double kGainMaxDb = 24.0;

    // Any thread.
    double paramValue(clap_id id) const;
    bool frozen() const { return paramValue(kParamFreeze) >= 0.5; }
    float analysisGain() const;   // linear

    // Main thread: the editor changes a parameter, as one gesture.
    void beginParamEdit(clap_id id);
    void setParamFromEditor(clap_id id, double value);
    void endParamEdit(clap_id id);

    // --- Source (standalone apps) ---

    // What analyze() receives.
    enum InputSource {
        SourceInput = 0,         // the plugin's audio input (in the apps: an input device)
        SourceSystemAudio = 1,   // everything the computer plays
    };

    // The standalone app hosts the plugin, on a system that lets it record what
    // is played.
    bool isApp() const { return _standalone; }
    bool systemAudioAvailable() const { return _standalone && SystemAudioCapture::available(); }
    // Any thread.
    int inputSource() const { return _source.load(std::memory_order_relaxed); }
    // Main thread. Stays on the input when system audio cannot be started.
    void setInputSource(int source);

    // Channels of the audio analyze() last received: 1 for a mono source
    // (the ring repeats it on both sides), else 2. Safe from any thread.
    uint32_t analysisChannels() const { return _analysisChannels.load(std::memory_order_relaxed); }

    // --- Display delay ---
    //
    // The displays show the audio when it is heard: Bluetooth headphones play
    // it a quarter of a second after it was analysed. The audio itself is never
    // delayed.
    static constexpr int kDelayOffsetMaxMs = 500;
    static constexpr double kDisplayDelayMax = 1.0;   // seconds

    // The system says how late the output device is.
    bool outputLatencyAvailable() const { return OutputLatency::available(); }
    // What is analysed is on its way to an output device: not in an app that
    // listens to an input. Any thread.
    bool analysesOutput() const { return !_standalone || inputSource() == SourceSystemAudio; }
    // Main thread. Whether the displays follow that, and milliseconds more (or
    // less) than it: kept for the output device while it is followed and known,
    // else with the project.
    bool followsOutputLatency() const { return _followOutput.load(std::memory_order_relaxed); }
    void setFollowsOutputLatency(bool follow);
    int delayOffsetMs() const {
        return correctsOutput() ? _outputLatency.correctionMs() : _delayOffsetMs.load(std::memory_order_relaxed);
    }
    // Limited to what leaves a delay of 0 or more.
    void setDelayOffsetMs(int milliseconds);
    // How far the displays are behind the analysed audio, in seconds. Any thread.
    double displayDelay() const { return _displayDelay.load(std::memory_order_relaxed); }

    // Where the host's song was in the audio history; nothing in the apps. Any thread.
    const SongTimeline& song() const { return _song; }

    // --- The standalone app ---
    //
    // Its audio devices and window, which the General settings page shows.
    // Only in the apps. Main thread.

    bool hasAppSettings() const { return _hostApp != nullptr; }

    struct AudioDevice {
        std::string id;     // stays the same between launches
        std::string name;
        std::vector<uint32_t> sampleRates;
        uint32_t channels = 0;
        bool inUse = false;
        bool isDefault = false;   // the system's default input
    };
    struct AudioSetup {
        std::string inputId;              // empty: the system's default input
        bool useInput = true;
        int32_t sampleRate = 0;           // the rate chosen in the settings; 0: the device's own
        uint32_t inputFirstChannel = 0;   // the first of the two input channels read, 0-based
        bool inputMono = false;           // that one alone
    };
    // The devices with inputs.
    std::vector<AudioDevice> audioInputs() const;
    // The device the app listens to, chosen or not; none while nothing is
    // open. While system audio is the source: the one it would open.
    AudioSetup audioSetup() const;
    // Why that is not the device chosen; empty when it is.
    std::string audioInputNotice() const;
    // The device chosen, by name, when the app is to listen to it and it is
    // not connected; else empty.
    std::string missingAudioInput() const;
    // The rate the app's audio runs at; 0 while no device is open.
    uint32_t audioSampleRate() const;
    // Has the app open its audio like this, shortly after this returns: until
    // then audioRequestPending().
    void setAudioSetup(const AudioSetup& setup);
    bool audioRequestPending() const;
    // The setup on an input device: with the channels and rate chosen for it
    // when it is the one remembered, else from channel 1 at its own rate.
    AudioSetup audioSetupOn(const AudioDevice& input) const;

    // The app window's title bar, where the app can hide it; saved with the state.
    bool canHideTitleBar() const { return _hostWindow != nullptr; }
    bool titleBarVisible() const { return _titleBarVisible; }
    void setTitleBarVisible(bool visible);
    // The app's window above other apps' windows.
    bool keepOnTop() const { return _keepOnTop; }
    void setKeepOnTop(bool onTop);
    // Re-read the General settings tab's values, if it is there (a parameter
    // changed). Main thread.
    void reloadAppSettings();

    // --- Settings ---

    // Main thread: the editor changed a setting.
    void settingsEdited();
    // Main thread: the editor asks to be `width` x `height` points (its own
    // resize grip). Clamped to the size limits; false if the host refused.
    bool requestEditorResize(uint32_t width, uint32_t height);
    // Main thread. The editor's size as settings text lines (empty before it
    // has one), and taking a size from such text: the open editor asks the
    // host for it, a closed one opens at it. Text without a size changes
    // nothing; a nonzero maximum (the screen) caps it. For presets that carry
    // the window size (Kathos Suite's).
    std::string editorSizeText() const;
    static std::string editorSizeText(uint32_t width, uint32_t height);
    void applyEditorSize(std::string_view text, uint32_t maxWidth = 0, uint32_t maxHeight = 0);
    // Plugin name, as in the descriptor.
    const char* name() const { return _plugin.desc->name; }
    // Several analyzers share this plugin's parameters (Kathos Suite's panels).
    virtual bool hasPanels() const { return false; }
    // Sample rate of the audio analyze() receives: the system audio's while
    // that is the source, else the current (or last) activation's; 0 before
    // the first. Safe from any thread.
    double sampleRate() const {
        const double system = _systemRate.load(std::memory_order_relaxed);
        return system > 0 ? system : _sampleRate.load(std::memory_order_relaxed);
    }

    // The host renders offline (a bounce): process() is not in a hurry and
    // may wait. Never in the apps. Any thread.
    bool renderingOffline() const { return _offline.load(std::memory_order_relaxed); }

protected:
    // Main thread. Settings to and from text; decodeSettings starts from the
    // defaults and must leave sanitized settings.
    virtual std::string encodeSettings() const { return {}; }
    virtual void decodeSettings(std::string_view text) { (void)text; }
    // Main thread. The settings text a new instance starts from: the user's
    // saved default, if any.
    virtual std::string defaultSettings() const;

    // Audio thread, or Core Audio's IO thread while the source is system
    // audio; never both at once. Called once per block with the input
    // channels, before the audio is passed through. Must not allocate, lock
    // or log.
    virtual void analyze(const float* const* channels, uint32_t channelCount, uint32_t frames) {
        (void)channels; (void)channelCount; (void)frames;
    }
    // The audio history analyze() writes to: its readers get the audio
    // displayDelay() late.
    virtual AudioRing* history() { return nullptr; }
    // Offline rendering only, right after analyze() and on the same thread:
    // take the block in here if the main thread might not get to it in time.
    // May lock and allocate.
    virtual void analyzeOffline() {}
    // Main thread, while deactivated.
    virtual bool onActivate(double sampleRate, uint32_t minFrames, uint32_t maxFrames) {
        (void)sampleRate; (void)minFrames; (void)maxFrames;
        return true;
    }
    virtual void onDeactivate() {}
    // Extensions beyond the shared ones. Return nullptr if unknown.
    virtual const void* extension(const char* id) { (void)id; return nullptr; }

    // Main thread. The editor shown while the host opens the plugin window,
    // created at `width` x `height` points; nullptr means no GUI at all.
    virtual std::unique_ptr<Editor> createEditor(uint32_t width, uint32_t height) {
        (void)width; (void)height;
        return nullptr;
    }
    virtual bool hasEditor() const { return false; }
    virtual EditorSizeLimits editorSizeLimits() const { return {}; }

    const clap_host* host() const { return _host; }

private:
    // clap_plugin
    bool init();
    void destroy();
    bool activate(double sampleRate, uint32_t minFrames, uint32_t maxFrames);
    void deactivate();
    clap_process_status process(const clap_process* process);
    const void* getExtension(const char* id);

    // params
    bool paramInfo(uint32_t index, clap_param_info* info) const;
    bool paramValueToText(clap_id id, double value, char* out, uint32_t size) const;
    bool paramTextToValue(clap_id id, const char* text, double* value) const;
    void handleInputEvents(const clap_input_events* in);
    void emitEditorEvents(const clap_output_events* out);

    // audio-ports / configurable-audio-ports
    uint32_t portCount(bool isInput) const;
    bool portInfo(uint32_t index, bool isInput, clap_audio_port_info* info) const;
    bool canApplyConfiguration(const clap_audio_port_configuration_request* requests, uint32_t count,
                               uint32_t& inChannels, uint32_t& outChannels) const;

    // render
    bool setRenderMode(clap_plugin_render_mode mode);

    // state
    bool saveState(const clap_ostream* stream);
    bool loadState(const clap_istream* stream);

    // gui
    bool guiCreate(const char* api, bool isFloating);
    void guiDestroy();
    // Sizes as the host counts them: pixels or points (Platform.h).
    bool guiSetSize(uint32_t width, uint32_t height);
    void guiClampSize(uint32_t& width, uint32_t& height) const;
    bool guiSetScale(double scale);
    bool requestHostSize(uint32_t width, uint32_t height);
    uint32_t hostLength(double points) const;
    // In points.
    void clampEditorSize(uint32_t& width, uint32_t& height) const;
    static uint32_t wholePoints(double length);

    // app
    bool showAppSettings();
    void requestAudio();
    std::vector<AudioDevice> listInputs() const;   // without their rates
    const AudioDevice* chosenDevice(const std::vector<AudioDevice>& inputs) const;
    static const AudioDevice* openDevice(const std::vector<AudioDevice>& inputs);
    bool inputSettled() const;

    // source
    void updateSystemAudio();
    static void systemAudioSink(void* context, const float* const* channels, uint32_t channelCount, uint32_t frames,
                                double sampleRate, double age);

    // Before analyze(), on its thread.
    void noteSong(const clap_event_transport* transport, double sampleRate);

    // display delay
    // Before analyze(), on its thread; `age` as SystemAudioCapture gives it.
    void updateDisplayDelay(double sampleRate, double age);
    bool correctsOutput() const { return analysesOutput() && followsOutputLatency() && _outputLatency.hasDevice(); }

    static PluginBase* self(const clap_plugin* plugin);

    clap_plugin _plugin{};
    const clap_host* _host;
    bool _active = false;
    uint32_t _inChannels = 2;
    uint32_t _outChannels = 2;
    std::atomic<double> _sampleRate{0.0};
    // clap-wrapper's standalone app hosts the plugin. It plays the output on
    // the speakers while recording the input: passing audio through would
    // feed back, so the output is muted there.
    bool _standalone = false;

    // analyze() has one caller at a time. The source says whose turn it is;
    // each side announces itself before checking it and yields a block when
    // the other is still inside (while the source changes).
    std::atomic<int> _source{SourceInput};
    std::atomic<bool> _hostAnalysing{false};
    std::atomic<bool> _systemAnalysing{false};
    std::atomic<double> _systemRate{0.0};   // 0 unless system audio is arriving
    std::atomic<uint32_t> _analysisChannels{2};
    // The app opens channels in pairs: which one of them is wanted alone, 0 or
    // 1, or both.
    static constexpr int kBothChannels = -1;
    std::atomic<int> _monoChannel{kBothChannels};
    std::unique_ptr<SystemAudioCapture> _systemAudio;

    OutputLatency _outputLatency;   // watched while there is an editor
    std::atomic<bool> _followOutput{true};
    std::atomic<int> _delayOffsetMs{0};
    std::atomic<double> _displayDelay{0.0};
    std::atomic<double> _followedDelay{0.0};   // analyze()'s thread: the output's part of it

    SongTimeline _song;

    std::atomic<bool> _offline{false};   // CLAP_RENDER_OFFLINE

    // Parameter values, and edits from the editor waiting to be reported to
    // the host from process() or flush(): kEditBegin / kEditValue / kEditEnd.
    std::atomic<double> _params[kParamCount];
    std::atomic<uint32_t> _pendingEdits[kParamCount];

    const clap_host_params* _hostParams = nullptr;
    const clap_host_state* _hostState = nullptr;
    const clap_host_gui* _hostGui = nullptr;

    std::unique_ptr<Editor> _editor;
    std::unique_ptr<AppSettings> _appSettings;   // with the editor, in the apps and Kathos Suite
    const void* _hostApp = nullptr;               // the app's clap_wrapper_standalone_features
    const void* _hostWindow = nullptr;            // the app's StandaloneWindowExtension
    bool _titleBarVisible = true;
    bool _keepOnTop = false;
    // The input device chosen in the settings, now or before the last quit,
    // with its channels and rate. Kept and saved also while it is not
    // connected and the app runs on another. No name: the system's default.
    struct ChosenInput {
        bool used = true;         // false: no input at all
        std::string id;           // empty in a state up to 0.3.2, until the device is seen
        std::string name;
        uint32_t firstChannel = 0;
        bool mono = false;        // that channel alone, else it and the next
        int32_t sampleRate = 0;   // 0: the device's own
    };
    ChosenInput _chosenInput;
    // The channels read from `device`, as far as they were `chosen` on it.
    struct InputChannels {
        uint32_t first = 0;
        bool mono = false;
    };
    InputChannels channelsOf(const AudioDevice& device, bool chosen) const;
    void saveAudioSetup(StateWriter& w) const;
    void loadAudioSetup(const StateReader& r);
    double _editorWidth = 0.0;    // points; 0 until the first editor or a loaded state
    double _editorHeight = 0.0;
    double _scale = 1.0;          // what the host counts in, per point
    bool _hostSetScale = false;
    bool _editorAttached = false;

    static const clap_plugin_audio_ports s_audioPorts;
    static const clap_plugin_configurable_audio_ports s_configurablePorts;
    static const clap_plugin_latency s_latency;
    static const clap_plugin_params s_params;
    static const clap_plugin_render s_render;
    static const clap_plugin_state s_state;
    static const clap_plugin_gui s_gui;
};

// Factory for a bundle that contains exactly one plugin type.
template <typename Plugin>
struct SinglePluginFactory {
    static const void* get(const char* factoryId) {
        static const clap_plugin_factory factory{
            [](const clap_plugin_factory*) -> uint32_t { return 1; },
            [](const clap_plugin_factory*, uint32_t index) -> const clap_plugin_descriptor* {
                return index == 0 ? &Plugin::descriptor : nullptr;
            },
            [](const clap_plugin_factory*, const clap_host* host, const char* pluginId) -> const clap_plugin* {
                if (!clap_version_is_compatible(host->clap_version)) return nullptr;
                if (std::strcmp(pluginId, Plugin::descriptor.id) != 0) return nullptr;
                return (new Plugin(host))->clapPlugin();
            },
        };
        return std::strcmp(factoryId, CLAP_PLUGIN_FACTORY_ID) == 0 ? &factory : nullptr;
    }
};

} // namespace kathos
