//
//  TunerEditor.h
//  kathos-tuner
//

#pragma once

#include "TunerModule.h"

#include <kathos/plugin/Editor.h>

#include <memory>

// The tuner's editor (TunerEditor.cpp). Kept behind a factory so the plugin
// code stays plain C++.
std::unique_ptr<kathos::Editor> makeTunerEditor(TunerModule& module, uint32_t width, uint32_t height);
