//
//  SpectrogramEditor.h
//  kathos-spectrogram
//

#pragma once

#include "SpectrogramModule.h"

#include <kathos/plugin/Editor.h>

#include <memory>

// The spectrogram's editor (SpectrogramEditor.cpp). Kept behind a factory so
// the plugin code stays plain C++.
std::unique_ptr<kathos::Editor> makeSpectrogramEditor(SpectrogramModule& module, uint32_t width, uint32_t height);
