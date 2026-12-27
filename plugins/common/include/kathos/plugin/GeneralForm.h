//
//  GeneralForm.h
//  kathos-plugin-common
//
//  The rows of the General settings tab (AppSettings.h), the same on every
//  system: in the standalone apps the audio devices, the source and the window;
//  in Kathos Suite the input gain and freeze its panels share and which panels
//  show. Compiled into each plugin, beside its editor.
//

#pragma once

#include "kathos/plugin/PluginBase.h"

#include <kathos/render/Form.h>

#include <cstdint>
#include <functional>
#include <vector>

namespace kathos {

class Editor;

class GeneralForm {
public:
    // `later` runs a function on the main thread after so many seconds, if the
    // page is still there.
    using Later = std::function<void(double seconds, std::function<void()> work)>;
    GeneralForm(PluginBase& plugin, Editor& editor, Later later)
        : _plugin(plugin), _editor(editor), _later(std::move(later)) {}

    // The rows for the devices there are now.
    ui::Form build();
    // The app has opened its audio as asked: build() gives other rows.
    std::function<void()> onChanged;

private:
    const PluginBase::AudioDevice* chosenInput(const PluginBase::AudioSetup& s) const;
    std::vector<uint32_t> inputRates(const PluginBase::AudioSetup& s) const;
    void apply(PluginBase::AudioSetup s);
    void applyToDevice(const PluginBase::AudioSetup& s);
    void showWhenApplied(int tries);

    PluginBase& _plugin;
    Editor& _editor;
    Later _later;
    std::vector<PluginBase::AudioDevice> _inputs;   // as the form lists them
};

} // namespace kathos
