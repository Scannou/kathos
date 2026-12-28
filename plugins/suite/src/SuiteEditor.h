//
//  SuiteEditor.h
//  kathos-suite
//

#pragma once

#include <kathos/plugin/Editor.h>

#include <memory>

class SuitePlugin;

// The suite's editor (SuiteEditor.cpp). Kept behind a factory so the plugin
// code stays plain C++.
std::unique_ptr<kathos::Editor> makeSuiteEditor(SuitePlugin& plugin, uint32_t width, uint32_t height);
