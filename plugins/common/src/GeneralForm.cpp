//
//  GeneralForm.cpp
//  kathos-plugin-common
//

#include "kathos/plugin/GeneralForm.h"

#include "kathos/plugin/Editor.h"
#include "kathos/plugin/EditorSupport.h"
#include "kathos/plugin/Platform.h"

#include <algorithm>
#include <utility>

namespace kathos {

using namespace ui;

namespace {
constexpr int kNoInput = -1;   // else the index in _inputs
constexpr int kDeviceRate = 0;
} // namespace

Form GeneralForm::build() {
    PluginBase* p = &_plugin;
    _inputs = p->audioInputs();
    const auto devicesUsed = [p] { return p->inputSource() == PluginBase::SourceInput; };
    const auto appOnly = [p] { return p->hasAppSettings(); };

    Form f;
    f.push_back(section("Audio"));
    f.back().visible = appOnly;
    // The rows below depend on it: what is open, and why nothing is.
    Row source = editor::inputSourceRow(_plugin);
    source.set = [this, set = std::move(source.set)](double v) {
        set(v);
        showWhenApplied(20);
    };
    f.push_back(std::move(source));

    f.push_back(section("Input device"));
    f.back().visible = appOnly;

    const std::string notice = p->audioInputNotice();
    std::vector<std::pair<std::string, int>> inputs{{"None", kNoInput}};
    for (size_t i = 0; i < _inputs.size(); ++i) inputs.emplace_back(_inputs[i].name, static_cast<int>(i));
    Row in = popup(
        "Input device", std::move(inputs),
        [this] {
            const auto* d = chosenInput(_plugin.audioSetup());
            return d != nullptr ? static_cast<int>(d - _inputs.data()) : kNoInput;
        },
        [this](int v) {
            PluginBase::AudioSetup s;
            s.useInput = v >= 0 && static_cast<size_t>(v) < _inputs.size();
            if (s.useInput) s = _plugin.audioSetupOn(_inputs[static_cast<size_t>(v)]);
            apply(s);
        },
        notice.empty() ? "What the analyzers listen to while Source is Input device." : notice);
    in.enabled = devicesUsed;
    in.visible = appOnly;
    f.push_back(std::move(in));

    // Pairs: 1/2, 3/4, ..., then every channel alone. As one number each.
    const auto choice = [](uint32_t first, bool mono) { return static_cast<int>(2 * first + (mono ? 1 : 0)); };
    std::vector<std::pair<std::string, int>> channels;
    const PluginBase::AudioDevice* input = chosenInput(_plugin.audioSetup());
    const uint32_t channelCount = input != nullptr ? input->channels : 0;
    for (uint32_t c = 0; c + 1 < channelCount; c += 2) {
        channels.emplace_back(std::to_string(c + 1) + "/" + std::to_string(c + 2), choice(c, false));
    }
    for (uint32_t c = 0; c < channelCount; ++c) channels.emplace_back(std::to_string(c + 1) + " (mono)", choice(c, true));
    Row ch = popup(
        "Input channels", std::move(channels),
        [p, choice] {
            const auto s = p->audioSetup();
            return choice(s.inputFirstChannel, s.inputMono);
        },
        [this](int v) {
            auto s = _plugin.audioSetup();
            s.inputFirstChannel = static_cast<uint32_t>(v) / 2;
            s.inputMono = v % 2 == 1;
            applyToDevice(s);
        },
        "Two channels as left and right, or one alone, such as a microphone or an instrument: it then "
        "counts as mono. To analyse what an audio interface plays, send its output back to one of its "
        "inputs (on RME interfaces: Loopback in TotalMix FX) and pick that input's channels.");
    ch.enabled = [p, channelCount] { return p->inputSource() == PluginBase::SourceInput && channelCount > 1; };
    ch.visible = appOnly;
    f.push_back(std::move(ch));

    // Known only while the input is open.
    const bool open = channelCount > 0 && devicesUsed() && _plugin.audioSampleRate() > 0;
    std::vector<std::pair<std::string, int>> rates{
        {open ? "Set by the device (" + std::to_string(_plugin.audioSampleRate()) + " Hz)" : "Set by the device",
         kDeviceRate}};
    for (uint32_t r : inputRates(_plugin.audioSetup())) rates.emplace_back(std::to_string(r) + " Hz", static_cast<int>(r));
    Row rate = popup(
        "Sample rate", std::move(rates), [p] { return p->audioSetup().sampleRate; },
        [this](int v) {
            auto s = _plugin.audioSetup();
            s.sampleRate = v;
            applyToDevice(s);
        },
        "A rate chosen here is set on the input device, for every app that uses it. Set by the device: the "
        "app follows the rate the device has.");
    rate.enabled = [devicesUsed, channelCount] { return devicesUsed() && channelCount > 0; };
    rate.visible = appOnly;
    f.push_back(std::move(rate));

    Row reset = button("Reset to System Default", [this] { apply({}); },
                       std::string("The input device chosen in ") + platform::soundSettings() + ", channels 1/2.");
    reset.enabled = devicesUsed;
    reset.visible = appOnly;
    f.push_back(std::move(reset));

    // Kathos Suite's panels share these, so they are here instead of on
    // each panel's tab.
    if (_plugin.hasPanels()) editor::addInputSection(f, _plugin);
    editor::addPanelsSection(f, _editor);

    f.push_back(section("Window"));
    f.back().visible = appOnly;
    Row titleBar = checkbox(
        "Show title bar", [p] { return p->titleBarVisible(); }, [p](bool v) { p->setTitleBarVisible(v); },
        "Hidden, the analyzers fill the window. Drag the window's top edge to move it, or hold \u2318 and "
        "drag anywhere in it. The close, minimize and zoom buttons appear while the pointer is over the "
        "top edge.");
    titleBar.visible = [p] { return p->canHideTitleBar(); };
    f.push_back(std::move(titleBar));
    Row onTop = checkbox(
        "Keep on top", [p] { return p->keepOnTop(); }, [p](bool v) { p->setKeepOnTop(v); },
        "The window stays above other apps' windows, so the analyzers stay in view while you work "
        "in another app.");
    onTop.visible = appOnly;
    f.push_back(std::move(onTop));
    return f;
}

// The input device `s` chooses, as the form lists it; null for none.
const PluginBase::AudioDevice* GeneralForm::chosenInput(const PluginBase::AudioSetup& s) const {
    if (!s.useInput) return nullptr;
    const auto it = std::find_if(_inputs.begin(), _inputs.end(), [&s](const auto& d) { return d.id == s.inputId; });
    return it == _inputs.end() ? nullptr : &*it;
}

// Sample rates the input device of `s` offers. The app opens no output
// device for the analyzers, so the input alone sets the rate.
std::vector<uint32_t> GeneralForm::inputRates(const PluginBase::AudioSetup& s) const {
    const PluginBase::AudioDevice* in = chosenInput(s);
    if (in == nullptr) return {};
    std::vector<uint32_t> rates = in->sampleRates;
    std::sort(rates.begin(), rates.end());
    return rates;
}

// Reopen the audio with `s`, then show the rates and channels of the
// device now chosen.
void GeneralForm::apply(PluginBase::AudioSetup s) {
    const std::vector<uint32_t> rates = inputRates(s);
    if (std::find(rates.begin(), rates.end(), static_cast<uint32_t>(s.sampleRate)) == rates.end()) {
        s.sampleRate = kDeviceRate;
    }
    _plugin.setAudioSetup(s);
    showWhenApplied(20);
}

// For its channels and rate. When the device has gone since the form was
// built there is none to set them on, and `s` would open the default.
void GeneralForm::applyToDevice(const PluginBase::AudioSetup& s) {
    if (chosenInput(s) != nullptr) apply(s);
    else showWhenApplied(0);
}

// The app reopens its audio a moment later, at most a few seconds. Never
// before the control that called this has finished with its row.
void GeneralForm::showWhenApplied(int tries) {
    constexpr double kWait = 0.1;
    _later(kWait, [this, tries] {
        if (tries > 0 && _plugin.audioRequestPending()) showWhenApplied(tries - 1);
        else if (onChanged) onChanged();
    });
}

} // namespace kathos
