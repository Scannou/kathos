//
//  Menus.h
//  kathos-render
//
//  Menus (Menu.h, PresetMenu.h) as AppKit shows them, menu items that run a
//  block, and the About dialog. Objective-C++ only.
//

#pragma once

#import <Cocoa/Cocoa.h>

#include "kathos/render/Menu.h"
#include "kathos/render/ObjCNames.h"
#include "kathos/render/PresetMenu.h"
#include "kathos/render/PresetSource.h"

#include <memory>
#include <string>

NS_ASSUME_NONNULL_BEGIN

@interface KathosMenuItem : NSMenuItem
+ (instancetype)itemWithTitle:(NSString *)title handler:(void (^)(void))handler;
@end

namespace kathos::ui {

// Add `items` at the end of `menu`, and a menu of them.
void addItems(NSMenu* menu, const Menu& items);
NSMenu* menuOf(const std::string& title, const Menu& items);

// Dialogs run as sheets on `anchor`'s window (or modally without one).
NSMenu* makePresetMenu(const PresetSource& source, NSView* anchor);

// The Presets menu's dialogs, as sheets on `anchor`'s window.
std::shared_ptr<PresetDialogs> sheetDialogs(NSView* _Nullable anchor);

// For an editor that goes while a menu or a dialog of its own is open (the
// host removed the plugin): the items' handlers and the dialogs' buttons
// would act on what is no longer there.
// Every item of `menu`, submenus included, does nothing from now on.
void disarmMenu(NSMenu* _Nullable menu);
// End the sheets opened for `anchor`, as if they were cancelled.
void closeDialogs(NSView* anchor);
// A sheet of one's own that closeDialogs is to end too.
void dialogOpened(NSWindow* sheet, NSView* anchor);

struct AboutInfo {
    std::string name;          // "Kathos Analyzer"
    std::string version;       // "0.1.0"
    std::string description;   // one line
    std::string url;           // project page, shown as a link; empty for none
    uint32_t lightColor = 0xFF1B8A3A, darkColor = 0xFF4CFF7C;   // the mark, ARGB
};

// The About dialog: the Kathos mark, name, version and when it was built,
// description, license and a link to the project page, with a button for
// the third-party notices when the bundle carries them.
void showAbout(const AboutInfo& info, NSView* anchor);

// The third-party notices file, formatted for reading, as a sheet on
// `anchor`'s window (or a modal window without one). Defined in Notices.mm.
void showNotices(NSURL* file, NSView* _Nullable anchor);

} // namespace kathos::ui

NS_ASSUME_NONNULL_END
