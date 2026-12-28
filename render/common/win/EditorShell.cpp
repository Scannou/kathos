//
//  EditorShell.cpp
//  kathos-render
//
//  EditorShell on Windows: see EditorWindow.h.
//

#include "kathos/render/EditorShell.h"

#include "EditorWindow.h"

namespace kathos::ui {

struct EditorShell::Native {
    EditorWindow window;
};

EditorShell::EditorShell(EditorClient& client, void* content, Size size, const EditorInfo& info)
    : _native(new Native{{client, *static_cast<WindowContent*>(content), size, info}}) {}

EditorShell::~EditorShell() = default;

void* EditorShell::system() const { return &_native->window; }

bool EditorShell::attach(void* parent) { return _native->window.attach(static_cast<HWND>(parent)); }
void EditorShell::setSize(Size size) { _native->window.setSize(size); }
void EditorShell::setScale(double scale) { _native->window.setScale(scale); }
void EditorShell::setVisible(bool visible) { _native->window.setVisible(visible); }
void* EditorShell::view() const { return _native->window.window(); }
void* EditorShell::settingsWindow() const { return &_native->window.settings(); }
void EditorShell::showAbout() { _native->window.showAbout(_native->window.window()); }

void EditorShell::reloadSettings() { _native->window.reloadSettings(); }
void EditorShell::refresh() { _native->window.refresh(); }
void EditorShell::setBrand(uint32_t light, uint32_t dark) { _native->window.setBrand(light, dark); }
void EditorShell::setAppearance(int appearance) { _native->window.setAppearance(appearance); }
double EditorShell::toolbarInsetRight() const { return _native->window.toolbarInsetRight(); }
void EditorShell::setToolbarInsetRight(double inset) { _native->window.setToolbarInsetRight(inset); }

} // namespace kathos::ui
