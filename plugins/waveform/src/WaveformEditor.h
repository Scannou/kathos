//
//  WaveformEditor.h
//  kathos-waveform
//

#pragma once

#include "WaveformModule.h"

#include <kathos/plugin/Editor.h>

#include <memory>

// The waveform's editor (WaveformEditor.cpp). Kept behind a factory so
// the plugin code stays plain C++.
std::unique_ptr<kathos::Editor> makeWaveformEditor(WaveformModule& module, uint32_t width, uint32_t height);
