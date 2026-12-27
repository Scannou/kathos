//
//  ScopeEditor.h
//  kathos-scope
//

#pragma once

#include "ScopeModule.h"

#include <kathos/plugin/Editor.h>

#include <memory>

// The scope's editor (ScopeEditor.cpp). Kept behind a factory so the plugin
// code stays plain C++.
std::unique_ptr<kathos::Editor> makeScopeEditor(ScopeModule& module, uint32_t width, uint32_t height);
