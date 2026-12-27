//
//  MeterEditor.h
//  kathos-meter
//

#pragma once

#include "MeterMeasurement.h"
#include "MeterModule.h"

#include <kathos/plugin/Editor.h>

#include <memory>

// The meter's editor (MeterEditor.cpp). Kept behind a factory so the plugin
// code stays plain C++.
std::unique_ptr<kathos::Editor> makeMeterEditor(MeterModule& module, MeterMeasurement& measurement, uint32_t width,
                                             uint32_t height);
