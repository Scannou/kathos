//
//  SpectrumEditor.h
//  kathos-spectrum
//

#pragma once

#include "SpectrumModule.h"

#include <kathos/plugin/Editor.h>

#include <memory>

// The spectrum's editor (SpectrumEditor.cpp). Kept behind a factory so the
// plugin code stays plain C++.
std::unique_ptr<kathos::Editor> makeSpectrumEditor(SpectrumModule& module, uint32_t width, uint32_t height);
