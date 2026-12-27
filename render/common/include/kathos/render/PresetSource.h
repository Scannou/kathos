//
//  PresetSource.h
//  kathos-render
//
//  What a Presets menu works on. Plain C++.
//

#pragma once

#include <kathos/core/PresetStore.h>

#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace kathos::ui {

struct PresetSource {
    std::vector<std::pair<std::string, std::string>> factory;   // name, settings text
    PresetStore store;
    std::function<std::string()> currentText;                  // what Save writes
    std::function<void(const std::string&)> apply;             // load settings text
};

} // namespace kathos::ui
