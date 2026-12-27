//
//  EditorShell.mm
//  kathos-render
//

#include "kathos/render/EditorShell.h"

#import "kathos/render/AnimatedView.h"
#import "kathos/render/EditorRootView.h"
#import "kathos/render/Menus.h"

namespace kathos::ui {

struct EditorShell::Native {
    KathosAnimatedView* content;
    KathosEditorRootView* root;
};

EditorShell::EditorShell(EditorClient& client, void* content, Size size, const EditorInfo& info)
    : _native(std::make_unique<Native>()) {
    KathosAnimatedView* view = (__bridge KathosAnimatedView*)content;
    KathosEditorRootView* root = [[KathosEditorRootView alloc] initWithFrame:NSMakeRect(0, 0, size.w, size.h)
                                                                     content:view
                                                                       title:@(info.title.c_str())];
    _native->content = view;
    _native->root = root;
    [root setVersion:@(info.version.c_str()) description:@(info.description.c_str()) url:@(info.url.c_str())];

    EditorClient* editor = &client;
    __weak KathosEditorRootView* weakRoot = root;
    root.makeForm = ^Form { return editor->buildForm(); };
    root.settingsPanel.onChange = ^{ editor->formEdited(); };
    root.presetMenu = ^NSMenu* { return makePresetMenu(editor->presetSource(), weakRoot.dialogAnchor); };
    root.isFrozen = ^BOOL { return editor->isFrozen(); };
    root.toggleFreeze = ^{ editor->toggleFreeze(); };
    root.requestResize = ^BOOL(NSSize wanted) { return editor->requestResize({wanted.width, wanted.height}); };
    root.extendMenu = ^(NSMenu* menu) { addItems(menu, editor->menuItems()); };
    view.onFrame = ^(double timestamp) { editor->frame(timestamp); };
}

EditorShell::~EditorShell() {
    [_native->content stopAnimating];
    [_native->root detach];
}

bool EditorShell::attach(void* parent) {
    NSView* parentView = (__bridge NSView*)parent;
    if (parentView == nil) return false;
    [parentView addSubview:_native->root];
    return true;
}

void EditorShell::setSize(Size size) { [_native->root setFrameSize:NSMakeSize(size.w, size.h)]; }
void EditorShell::setScale(double) {}   // the views follow the window's backing scale
void EditorShell::setVisible(bool visible) { _native->root.hidden = !visible; }
void* EditorShell::view() const { return (__bridge void*)_native->root; }
void* EditorShell::system() const { return view(); }
void* EditorShell::settingsWindow() const { return (__bridge void*)_native->root.settingsWindow; }
void EditorShell::showAbout() { [_native->root showAbout]; }
void EditorShell::reloadSettings() { [_native->root reloadSettings]; }

void EditorShell::refresh() {
    [_native->root refreshFreeze];
    [_native->root snapContentToPixels];
}

void EditorShell::setBrand(uint32_t light, uint32_t dark) { [_native->root setBrandLightColor:light darkColor:dark]; }
void EditorShell::setAppearance(int appearance) { [_native->root setAppearanceMode:appearance]; }
double EditorShell::toolbarInsetRight() const { return _native->root.toolbarInsetRight; }
void EditorShell::setToolbarInsetRight(double inset) { _native->root.toolbarInsetRight = inset; }

} // namespace kathos::ui
