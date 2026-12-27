//
//  Menus.mm
//  kathos-render
//

#import "kathos/render/Menus.h"

#import "kathos/render/Logo.h"
#include "kathos/render/PresetMenu.h"
#import "kathos/render/ThemeColor.h"

#include <filesystem>
#include <memory>

@implementation KathosMenuItem {
    void (^_handler)(void);
}

+ (instancetype)itemWithTitle:(NSString *)title handler:(void (^)(void))handler {
    KathosMenuItem *item = [[self alloc] initWithTitle:title action:@selector(fire:) keyEquivalent:@""];
    item->_handler = [handler copy];
    item.target = item;
    return item;
}

- (void)fire:(id)sender {
    void (^handler)(void) = _handler;
    if (handler) handler();
}

- (void)disarm {
    _handler = nil;
}

@end

namespace kathos::ui {

namespace {

NSString* const kSupportUrl = @"https://ko-fi.com/scannou";

NSString* str(const std::string& s) {
    NSString* r = [NSString stringWithUTF8String:s.c_str()];
    return r ? r : @"";
}

// The sheets that are up, each with the view it was opened for. Kept here
// and not asked from the view's window: a host may take the view out of its
// window first, and the window's other sheets are not ours.
NSMapTable<NSWindow*, NSView*>* openSheets() {
    static NSMapTable* sheets = [NSMapTable weakToWeakObjectsMapTable];
    return sheets;
}

// Runs `alert` as a sheet when `anchor` is in a window, else modally, and
// passes the pressed button to `done`, which is not called for a sheet that
// closeDialogs ended.
void runAlert(NSAlert* alert, NSView* anchor, void (^done)(NSModalResponse)) {
    NSWindow* window = anchor.window;
    if (window) {
        NSWindow* sheet = alert.window;
        dialogOpened(sheet, anchor);
        [alert beginSheetModalForWindow:window completionHandler:^(NSModalResponse r) {
            if (![openSheets() objectForKey:sheet]) return;
            [openSheets() removeObjectForKey:sheet];
            done(r);
        }];
    } else {
        done([alert runModal]);
    }
}

void confirm(NSString* message, NSString* info, NSString* action, NSView* anchor, void (^yes)(void)) {
    NSAlert* alert = [[NSAlert alloc] init];
    alert.messageText = message;
    alert.informativeText = info;
    [alert addButtonWithTitle:action];
    [alert addButtonWithTitle:@"Cancel"];
    runAlert(alert, anchor, ^(NSModalResponse r) {
        if (r == NSAlertFirstButtonReturn) yes();
    });
}

void reportFailure(NSString* message, NSView* anchor) {
    NSAlert* alert = [[NSAlert alloc] init];
    alert.messageText = message;
    alert.alertStyle = NSAlertStyleWarning;
    runAlert(alert, anchor, ^(NSModalResponse) {});
}

// The Presets menu's dialogs, as sheets on `anchor`'s window (or modal without
// one).
class SheetDialogs final : public PresetDialogs {
public:
    explicit SheetDialogs(NSView* anchor) : _anchor(anchor) {}

    void askName(std::function<void(const std::string&)> save) override {
        NSAlert* alert = [[NSAlert alloc] init];
        alert.messageText = @"Save Preset";
        alert.informativeText = @"Saves the current settings under this name.";
        // Two lines, wrapping anywhere (names are often one long word with
        // underscores), so a long name can be read before saving.
        NSTextField* field = [[NSTextField alloc] initWithFrame:NSMakeRect(0, 0, 270, 40)];
        field.usesSingleLineMode = NO;
        field.cell.wraps = YES;
        field.cell.scrollable = NO;
        field.lineBreakMode = NSLineBreakByCharWrapping;
        field.maximumNumberOfLines = 2;
        field.placeholderString = @"Preset name";
        alert.accessoryView = field;
        [alert addButtonWithTitle:@"Save"];
        [alert addButtonWithTitle:@"Cancel"];
        alert.window.initialFirstResponder = field;

        const auto closing = _closing;
        runAlert(alert, _anchor, ^(NSModalResponse r) {
            if (r != NSAlertFirstButtonReturn) return;
            *closing = true;
            save(field.stringValue.UTF8String ? field.stringValue.UTF8String : "");
            *closing = false;
        });
    }

    void confirm(const std::string& message, const std::string& info, const std::string& action,
                 std::function<void()> yes) override {
        NSView* anchor = _anchor;
        NSString *shownMessage = str(message), *shownInfo = str(info), *shownAction = str(action);
        void (^ask)(void) = ^{ ui::confirm(shownMessage, shownInfo, shownAction, anchor, ^{ yes(); }); };
        if (!*_closing) {
            ask();
            return;
        }
        // A sheet cannot open while the previous one is closing. By then the
        // editor may be gone, and nobody is left to ask.
        dispatch_async(dispatch_get_main_queue(), ^{
            if (anchor.window) ask();
        });
    }

    void tellFailure(const std::string& message) override { reportFailure(str(message), _anchor); }

    std::string fileManager() const override { return "Finder"; }

    void showFolder(const std::filesystem::path& folder) override {
        [[NSWorkspace sharedWorkspace] openURL:[NSURL fileURLWithPath:str(folder.string()) isDirectory:YES]];
    }

private:
    __weak NSView* _anchor;
    // A sheet is ending, and what is asked next comes from it.
    std::shared_ptr<bool> _closing = std::make_shared<bool>(false);
};

// When this build was made: the time the bundle's executable was written
// (linked, or signed after), as ISO 8601 date and local time to the minute
// ("2026-12-13 18:47"). nil when it cannot be read. Read at run time rather
// than compiled in: a compiled-in time only changes when its own file is
// recompiled.
NSString* buildTime() {
    NSBundle* bundle = [NSBundle bundleForClass:[KathosMenuItem class]];
    NSURL* executable = bundle.executableURL;
    NSDate* date = nil;
    if (!executable || ![executable getResourceValue:&date forKey:NSURLContentModificationDateKey error:nil] || !date) {
        return nil;
    }
    NSDateFormatter* f = [[NSDateFormatter alloc] init];
    // A fixed locale: the user's calendar or 12-hour setting must not change
    // the format.
    f.locale = [NSLocale localeWithLocaleIdentifier:@"en_US_POSIX"];
    f.dateFormat = @"yyyy-MM-dd HH:mm";
    return [f stringFromDate:date];
}

} // namespace

void dialogOpened(NSWindow* sheet, NSView* anchor) {
    [openSheets() setObject:anchor forKey:sheet];
}

void closeDialogs(NSView* anchor) {
    for (NSWindow* sheet in openSheets().keyEnumerator.allObjects) {
        if ([openSheets() objectForKey:sheet] != anchor) continue;
        // Forgotten first: its completion handler then does nothing.
        [openSheets() removeObjectForKey:sheet];
        [sheet.sheetParent endSheet:sheet returnCode:NSModalResponseCancel];
    }
}

void disarmMenu(NSMenu* menu) {
    for (NSMenuItem* item in menu.itemArray) {
        if ([item isKindOfClass:[KathosMenuItem class]]) [(KathosMenuItem*)item disarm];
        disarmMenu(item.submenu);
    }
}

void showAbout(const AboutInfo& info, NSView* anchor) {
    NSAppearanceName match = [(anchor ? anchor.effectiveAppearance : NSApp.effectiveAppearance)
        bestMatchFromAppearancesWithNames:@[NSAppearanceNameAqua, NSAppearanceNameDarkAqua]];
    const uint32_t argb = [match isEqualToString:NSAppearanceNameDarkAqua] ? info.darkColor : info.lightColor;
    // The theme's main colour, in Display P3 like the views draw it.
    NSColor* color = colorFromARGB(argb | 0xFF000000u);

    NSAlert* alert = [[NSAlert alloc] init];
    alert.icon = logoImage(LogoKind::Mark, 64.0, color);
    alert.messageText = str(info.name);
    NSString* built = buildTime();
    NSString* version = built ? [NSString stringWithFormat:@"Version %@, built %@", str(info.version), built]
                              : [NSString stringWithFormat:@"Version %@", str(info.version)];
    alert.informativeText = [NSString stringWithFormat:@"%@\n%@\n\nCopyright \u00A9 2026 Scannou. MIT License.",
                                                       version, str(info.description)];
    if (!info.url.empty()) {
        // Shown without the scheme; clicking opens the page.
        NSString* url = str(info.url);
        NSString* shown = [[url stringByReplacingOccurrencesOfString:@"https://" withString:@""]
                              stringByReplacingOccurrencesOfString:@"http://" withString:@""];
        NSMutableParagraphStyle* centred = [[NSMutableParagraphStyle alloc] init];
        centred.alignment = NSTextAlignmentCenter;
        NSTextField* link = [NSTextField labelWithAttributedString:
            [[NSAttributedString alloc] initWithString:shown
                                            attributes:@{
                                                NSLinkAttributeName: [NSURL URLWithString:url],
                                                NSFontAttributeName: [NSFont systemFontOfSize:NSFont.smallSystemFontSize],
                                                NSParagraphStyleAttributeName: centred,
                                            }]];
        // Links in a label only react when it is selectable with attributes.
        link.selectable = YES;
        link.allowsEditingTextAttributes = YES;
        link.frame = NSMakeRect(0, 0, 220, 18);
        alert.accessoryView = link;
    }
    [alert addButtonWithTitle:@"OK"];
    // A link to the donation page; it only opens the browser.
    [alert addButtonWithTitle:@"Support on Ko-fi"];
    // Packaged builds carry the notices in the bundle (scripts/package.sh).
    NSBundle* bundle = [NSBundle bundleForClass:[KathosMenuItem class]];
    NSURL* notices = [bundle URLForResource:@"THIRD_PARTY_NOTICES" withExtension:@"txt"];
    if (notices) [alert addButtonWithTitle:@"Third-Party Notices"];
    runAlert(alert, anchor, ^(NSModalResponse r) {
        if (r == NSAlertSecondButtonReturn) {
            [[NSWorkspace sharedWorkspace] openURL:[NSURL URLWithString:kSupportUrl]];
        } else if (r == NSAlertThirdButtonReturn && notices) {
            // A sheet cannot open while the previous one is closing (nor
            // once the editor is gone).
            dispatch_async(dispatch_get_main_queue(), ^{
                if (anchor.window) showNotices(notices, anchor);
            });
        }
    });
}

void addItems(NSMenu* menu, const Menu& items) {
    for (const MenuItem& item : items) {
        if (item.title.empty()) {
            [menu addItem:[NSMenuItem separatorItem]];
            continue;
        }
        NSMenuItem* shown;
        if (item.run) {
            // Blocks capture C++ references as references: take a copy.
            const std::function<void()> run = item.run;
            shown = [KathosMenuItem itemWithTitle:str(item.title) handler:^{ run(); }];
        } else {
            shown = [[NSMenuItem alloc] initWithTitle:str(item.title) action:nil keyEquivalent:@""];
            if (item.submenu) shown.submenu = menuOf(item.title, *item.submenu);
        }
        shown.state = item.ticked ? NSControlStateValueOn : NSControlStateValueOff;
        shown.enabled = item.enabled;
        [menu addItem:shown];
    }
}

NSMenu* menuOf(const std::string& title, const Menu& items) {
    NSMenu* menu = [[NSMenu alloc] initWithTitle:str(title)];
    menu.autoenablesItems = NO;
    addItems(menu, items);
    return menu;
}

std::shared_ptr<PresetDialogs> sheetDialogs(NSView* anchor) { return std::make_shared<SheetDialogs>(anchor); }

NSMenu* makePresetMenu(const PresetSource& source, NSView* anchor) {
    return menuOf("Presets", presetMenu(source, sheetDialogs(anchor)));
}

} // namespace kathos::ui
