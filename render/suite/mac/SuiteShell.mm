//
//  SuiteShell.mm
//  kathos-render
//

#include "kathos/render/SuiteShell.h"

#import "SuiteView.h"

#import "kathos/render/EditorRootView.h"
#import "kathos/render/Menus.h"
#import "kathos/render/SettingsWindow.h"

#include <algorithm>

namespace kathos::ui {

namespace {
constexpr CGFloat kTitleBarRoom = 40.0;
}

struct SuiteShell::Native {
    SuiteClient& client;
    EditorInfo info;
    KathosSuiteView* view;
    KathosSettingsWindow* settings;
    // Gone with this: for what is still waiting for its turn.
    std::shared_ptr<int> alive = std::make_shared<int>(0);
};

SuiteShell::SuiteShell(SuiteClient& client, Size size, const EditorInfo& info)
    : _native(new Native{client, info, [[KathosSuiteView alloc] initWithFrame:NSMakeRect(0, 0, size.w, size.h)],
                         [[KathosSettingsWindow alloc] initWithTitle:[NSString stringWithFormat:@"Kathos %s Settings", info.title.c_str()]]}) {
    SuiteClient* suite = &client;
    _native->view.onLayoutEdit = ^(const suite::Layout& layout) { suite->editLayout(layout); };
    _native->view.requestResize = ^BOOL(NSSize wanted) { return suite->requestResize({wanted.width, wanted.height}); };
}

SuiteShell::~SuiteShell() {
    // An edit still waiting for its turn finds nobody.
    _native->view.onLayoutEdit = nil;
    [_native->settings close];
    [_native->view removeFromSuperview];
}

bool SuiteShell::attach(void* parent) {
    NSView* parentView = (__bridge NSView*)parent;
    if (parentView == nil) return false;
    [parentView addSubview:_native->view];
    return true;
}

void SuiteShell::setSize(Size size) { [_native->view setFrameSize:NSMakeSize(size.w, size.h)]; }
Size SuiteShell::size() const {
    const NSSize size = _native->view.bounds.size;
    return {size.width, size.height};
}
void SuiteShell::setScale(double) {}   // the views follow the window's backing scale
void SuiteShell::setVisible(bool visible) { _native->view.hidden = !visible; }
void* SuiteShell::view() const { return (__bridge void*)_native->view; }
void* SuiteShell::settingsWindow() const { return (__bridge void*)_native->settings; }

void SuiteShell::setLayout(const suite::Layout& layout) { [_native->view setLayout:layout]; }

Size SuiteShell::paneSize(int panel) const {
    const NSSize size = [_native->view paneForPanel:panel].bounds.size;
    return {size.width, size.height};
}

void* SuiteShell::pane(int panel) const { return (__bridge void*)[_native->view paneForPanel:panel]; }

void SuiteShell::addPanel(int panel, const std::string& name, EditorShell& editor) {
    KathosEditorRootView* root = (__bridge KathosEditorRootView*)editor.system();
    root.requestResize = nil;
    [root useSettingsWindow:_native->settings order:panel];
    root.toolbarAccessories = [_native->view toolbarItemsForPanel:panel];
    // After the items the panel adds itself.
    void (^own)(NSMenu*) = root.extendMenu;
    __weak KathosEditorRootView* weakRoot = root;
    NSString* presetsTitle = [NSString stringWithFormat:@"%s Presets", name.c_str()];
    SuiteClient* suite = &_native->client;
    root.extendMenu = ^(NSMenu* menu) {
        if (own) own(menu);
        // The panel's own presets, apart from the suite's.
        [menu itemWithTitle:@"Presets"].title = presetsTitle;
        addItems(menu, suite->suiteItems(sheetDialogs(weakRoot.dialogAnchor)));
    };
}

void SuiteShell::later(std::function<void()> work) {
    const std::weak_ptr<int> alive = _native->alive;
    dispatch_async(dispatch_get_main_queue(), ^{
        if (!alive.expired()) work();
    });
}

Size SuiteShell::screenRoom() const {
    NSScreen* own = _native->view.window.screen;
    NSScreen* screen = own ? own : NSScreen.mainScreen;
    if (screen == nil) return {};
    const NSRect visible = screen.visibleFrame;
    return {visible.size.width, std::max<CGFloat>(0.0, visible.size.height - kTitleBarRoom)};
}

void SuiteShell::showAbout(uint32_t light, uint32_t dark) {
    AboutInfo about;
    about.name = "Kathos " + _native->info.title;
    about.version = _native->info.version;
    about.description = _native->info.description;
    about.url = _native->info.url;
    about.lightColor = light;
    about.darkColor = dark;
    ui::showAbout(about, _native->view);
}

} // namespace kathos::ui
