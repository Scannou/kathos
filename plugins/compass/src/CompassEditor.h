//
//  CompassEditor.h
//  kathos-compass
//

#pragma once

#include "CompassModule.h"

#include <kathos/plugin/Editor.h>

#include <memory>

// The compass's editor (CompassEditor.cpp). Kept behind a factory so the plugin
// code stays plain C++.
std::unique_ptr<kathos::Editor> makeCompassEditor(CompassModule& module, uint32_t width, uint32_t height);
