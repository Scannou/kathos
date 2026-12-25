//
//  Notices.mm
//  kathos-render
//
//  The third-party notices (THIRD_PARTY_NOTICES.txt, made by
//  scripts/notices.sh) as a sheet: each component under a heading with what
//  it is used in, the license text reflowed to the width of the sheet, a
//  menu to jump to a component.
//

#import "kathos/render/Menus.h"

#import <objc/runtime.h>

#include <algorithm>
#include <memory>
#include <vector>

namespace kathos::ui {

namespace {

constexpr CGFloat kWidth = 620.0;
constexpr CGFloat kHeight = 560.0;
constexpr CGFloat kMargin = 20.0;
constexpr CGFloat kTopBar = 52.0;
constexpr CGFloat kBottomBar = 56.0;
// Hard-wrapped license lines are long; a shorter line ends where its author
// meant it to (a copyright line, a heading, the last line of a paragraph).
constexpr NSUInteger kWrappedLine = 48;

const char kHandlerKey = 0;

struct Notice {
    NSString* title;
    NSString* usedIn;
    NSMutableArray<NSString*>* lines;
};

BOOL isRule(NSString* line) {
    return line.length >= 20 && [line stringByTrimmingCharactersInSet:
                                          [NSCharacterSet characterSetWithCharactersInString:@"="]].length == 0;
}

// A line of comment dashes, as some license files are framed with.
BOOL isDecoration(NSString* trimmed) {
    return trimmed.length >= 10 && [trimmed stringByTrimmingCharactersInSet:
                                               [NSCharacterSet characterSetWithCharactersInString:@"/-*"]].length == 0;
}

// "(a) …", "1. …", "- …": starts a line of its own.
BOOL isListItem(NSString* trimmed) {
    static NSRegularExpression* const item =
        [NSRegularExpression regularExpressionWithPattern:@"^(\\([0-9a-z]{1,3}\\)|[0-9]{1,2}\\.|[-*•]) "
                                                  options:0
                                                    error:nil];
    return [item firstMatchInString:trimmed options:0 range:NSMakeRange(0, trimmed.length)] != nil;
}

// The file's sections: a rule, the name and version, "Used in: …", a rule,
// then the license text.
std::vector<Notice> parse(NSString* text, NSString** intro) {
    NSArray<NSString*>* lines = [text componentsSeparatedByCharactersInSet:NSCharacterSet.newlineCharacterSet];
    std::vector<Notice> notices;
    NSMutableArray<NSString*>* head = [NSMutableArray array];
    for (NSUInteger i = 0; i < lines.count; ++i) {
        if (isRule(lines[i]) && i + 3 < lines.count && isRule(lines[i + 3])) {
            NSString* usedIn = lines[i + 2];
            if ([usedIn hasPrefix:@"Used in: "]) usedIn = [usedIn substringFromIndex:9];
            notices.push_back({lines[i + 1], usedIn, [NSMutableArray array]});
            i += 3;
        } else if (notices.empty()) {
            [head addObject:lines[i]];
        } else {
            [notices.back().lines addObject:lines[i]];
        }
    }
    *intro = [[head componentsJoinedByString:@" "]
        stringByTrimmingCharactersInSet:NSCharacterSet.whitespaceAndNewlineCharacterSet];
    return notices;
}

// Paragraphs of the license text, hard-wrapped lines joined.
NSString* reflow(NSArray<NSString*>* lines) {
    NSCharacterSet* space = NSCharacterSet.whitespaceCharacterSet;
    NSMutableArray<NSString*>* paragraphs = [NSMutableArray array];
    NSMutableString* paragraph = nil;
    NSUInteger previous = 0;   // length of the paragraph's last line
    for (NSString* line in lines) {
        NSString* trimmed = [line stringByTrimmingCharactersInSet:space];
        if (isDecoration(trimmed)) continue;
        if (trimmed.length == 0) {
            if (paragraph) [paragraphs addObject:paragraph];
            paragraph = nil;
            continue;
        }
        if (!paragraph) {
            paragraph = [trimmed mutableCopy];
        } else {
            // A line separator keeps a short line's break, or a list item's or
            // copyright line's, inside the paragraph.
            const BOOL join = previous >= kWrappedLine && !isListItem(trimmed) && ![trimmed hasPrefix:@"Copyright"];
            [paragraph appendString:join ? @" " : @" "];
            [paragraph appendString:trimmed];
        }
        previous = trimmed.length;
    }
    if (paragraph) [paragraphs addObject:paragraph];
    return [paragraphs componentsJoinedByString:@"\n"];
}

NSAttributedString* format(const std::vector<Notice>& notices, std::vector<NSUInteger>& starts) {
    NSMutableAttributedString* out = [[NSMutableAttributedString alloc] init];

    NSMutableParagraphStyle* titleStyle = [[NSMutableParagraphStyle alloc] init];
    titleStyle.paragraphSpacingBefore = 22.0;
    NSMutableParagraphStyle* usedStyle = [[NSMutableParagraphStyle alloc] init];
    usedStyle.paragraphSpacing = 10.0;
    NSMutableParagraphStyle* bodyStyle = [[NSMutableParagraphStyle alloc] init];
    bodyStyle.paragraphSpacing = 8.0;
    bodyStyle.lineSpacing = 2.0;

    NSDictionary* title = @{
        NSFontAttributeName: [NSFont systemFontOfSize:15.0 weight:NSFontWeightSemibold],
        NSForegroundColorAttributeName: NSColor.labelColor,
        NSParagraphStyleAttributeName: titleStyle,
    };
    NSDictionary* used = @{
        NSFontAttributeName: [NSFont systemFontOfSize:NSFont.smallSystemFontSize],
        NSForegroundColorAttributeName: NSColor.secondaryLabelColor,
        NSParagraphStyleAttributeName: usedStyle,
    };
    NSDictionary* body = @{
        NSFontAttributeName: [NSFont systemFontOfSize:12.0],
        NSForegroundColorAttributeName: NSColor.labelColor,
        NSParagraphStyleAttributeName: bodyStyle,
    };

    starts.clear();
    for (size_t i = 0; i < notices.size(); ++i) {
        const Notice& n = notices[i];
        starts.push_back(out.length);
        NSString* heading = [n.title stringByAppendingString:@"\n"];
        if (i == 0) {
            // No space above the first heading.
            NSMutableDictionary* first = [title mutableCopy];
            first[NSParagraphStyleAttributeName] = [[NSParagraphStyle alloc] init];
            [out appendAttributedString:[[NSAttributedString alloc] initWithString:heading attributes:first]];
        } else {
            [out appendAttributedString:[[NSAttributedString alloc] initWithString:heading attributes:title]];
        }
        NSString* usedIn = [NSString stringWithFormat:@"Used in: %@\n", n.usedIn];
        [out appendAttributedString:[[NSAttributedString alloc] initWithString:usedIn attributes:used]];
        NSString* text = [reflow(n.lines) stringByAppendingString:@"\n"];
        [out appendAttributedString:[[NSAttributedString alloc] initWithString:text attributes:body]];
    }
    return out;
}

// A control's target, kept alive by the control.
void onAction(NSControl* control, void (^handler)(void)) {
    KathosMenuItem* holder = [KathosMenuItem itemWithTitle:@"" handler:handler];
    objc_setAssociatedObject(control, &kHandlerKey, holder, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    control.target = holder;
    control.action = holder.action;
}

NSTextField* label(NSString* text, NSFont* font, NSColor* color) {
    NSTextField* field = [NSTextField labelWithString:text];
    field.font = font;
    field.textColor = color;
    field.lineBreakMode = NSLineBreakByTruncatingTail;
    return field;
}

} // namespace

void showNotices(NSURL* file, NSView* _Nullable anchor) {
    NSString* text = [NSString stringWithContentsOfURL:file encoding:NSUTF8StringEncoding error:nil];
    if (text == nil) return;
    NSString* intro = nil;
    const std::vector<Notice> notices = parse(text, &intro);
    auto starts = std::make_shared<std::vector<NSUInteger>>();
    NSAttributedString* content = format(notices, *starts);

    NSWindow* sheet = [[NSWindow alloc] initWithContentRect:NSMakeRect(0, 0, kWidth, kHeight)
                                                  styleMask:NSWindowStyleMaskTitled | NSWindowStyleMaskResizable
                                                    backing:NSBackingStoreBuffered
                                                      defer:YES];
    sheet.title = @"Third-Party Notices";
    sheet.contentMinSize = NSMakeSize(440.0, 320.0);
    sheet.releasedWhenClosed = NO;
    NSView* root = sheet.contentView;

    // Top: the title and what the list is, with the jump menu beside them.
    NSTextField* heading = label(@"Third-Party Notices", [NSFont boldSystemFontOfSize:15.0], NSColor.labelColor);
    heading.frame = NSMakeRect(kMargin, kHeight - 30.0, 300.0, 20.0);
    heading.autoresizingMask = NSViewMinYMargin | NSViewWidthSizable;
    [root addSubview:heading];
    NSTextField* subtitle = label(intro.length ? intro : @"", [NSFont systemFontOfSize:NSFont.smallSystemFontSize],
                                  NSColor.secondaryLabelColor);
    subtitle.frame = NSMakeRect(kMargin, kHeight - 48.0, 360.0, 16.0);
    subtitle.autoresizingMask = NSViewMinYMargin | NSViewWidthSizable;
    [root addSubview:subtitle];

    NSPopUpButton* jump = [[NSPopUpButton alloc] initWithFrame:NSMakeRect(kWidth - kMargin - 200.0, kHeight - 42.0,
                                                                         200.0, 26.0)
                                                     pullsDown:YES];
    jump.autoresizingMask = NSViewMinXMargin | NSViewMinYMargin;
    [jump addItemWithTitle:@"Jump to"];
    for (const Notice& n : notices) [jump addItemWithTitle:n.title];
    [root addSubview:jump];

    NSBox* topLine = [[NSBox alloc] initWithFrame:NSMakeRect(0, kHeight - kTopBar - 1.0, kWidth, 1.0)];
    topLine.boxType = NSBoxSeparator;
    topLine.autoresizingMask = NSViewMinYMargin | NSViewWidthSizable;
    [root addSubview:topLine];

    // The text, scrolling.
    NSScrollView* scroll = [[NSScrollView alloc]
        initWithFrame:NSMakeRect(0, kBottomBar, kWidth, kHeight - kTopBar - kBottomBar - 1.0)];
    scroll.autoresizingMask = NSViewWidthSizable | NSViewHeightSizable;
    scroll.hasVerticalScroller = YES;
    scroll.borderType = NSNoBorder;
    scroll.drawsBackground = NO;
    NSTextView* textView = [[NSTextView alloc] initWithFrame:NSMakeRect(0, 0, kWidth, scroll.contentSize.height)];
    textView.editable = NO;
    textView.selectable = YES;
    textView.drawsBackground = NO;
    textView.textContainerInset = NSMakeSize(kMargin - 5.0, 16.0);
    textView.autoresizingMask = NSViewWidthSizable;
    textView.verticallyResizable = YES;
    textView.horizontallyResizable = NO;
    textView.maxSize = NSMakeSize(CGFLOAT_MAX, CGFLOAT_MAX);
    textView.textContainer.widthTracksTextView = YES;
    [textView.textStorage setAttributedString:content];
    scroll.documentView = textView;
    [root addSubview:scroll];

    NSBox* bottomLine = [[NSBox alloc] initWithFrame:NSMakeRect(0, kBottomBar, kWidth, 1.0)];
    bottomLine.boxType = NSBoxSeparator;
    bottomLine.autoresizingMask = NSViewMaxYMargin | NSViewWidthSizable;
    [root addSubview:bottomLine];

    // Bottom: the plain file, and Done.
    NSButton* plain = [NSButton buttonWithTitle:@"Open as Text File" target:nil action:nil];
    [plain sizeToFit];
    plain.frame = NSMakeRect(kMargin - 6.0, 14.0, plain.frame.size.width, plain.frame.size.height);
    plain.autoresizingMask = NSViewMaxXMargin | NSViewMaxYMargin;
    onAction(plain, ^{ [[NSWorkspace sharedWorkspace] openURL:file]; });
    [root addSubview:plain];

    NSButton* done = [NSButton buttonWithTitle:@"Done" target:nil action:nil];
    done.keyEquivalent = @"\r";
    done.frame = NSMakeRect(kWidth - kMargin - 88.0, 14.0, 94.0, plain.frame.size.height);
    done.autoresizingMask = NSViewMinXMargin | NSViewMaxYMargin;
    [root addSubview:done];

    __weak NSTextView* weakText = textView;
    __weak NSPopUpButton* weakJump = jump;
    onAction(jump, ^{
        NSTextView* view = weakText;
        const NSInteger index = weakJump.indexOfSelectedItem - 1;   // item 0 is the title
        if (!view || index < 0 || index >= static_cast<NSInteger>(starts->size())) return;
        NSLayoutManager* layout = view.layoutManager;
        const NSRange glyphs = [layout glyphRangeForCharacterRange:NSMakeRange((*starts)[index], 1)
                                              actualCharacterRange:nullptr];
        [layout ensureLayoutForGlyphRange:NSMakeRange(0, NSMaxRange(glyphs))];
        const NSRect line = [layout boundingRectForGlyphRange:glyphs inTextContainer:view.textContainer];
        NSClipView* clip = view.enclosingScrollView.contentView;
        const CGFloat maxY = std::max<CGFloat>(0.0, NSHeight(view.frame) - NSHeight(clip.bounds));
        const CGFloat y = std::min(maxY, std::max<CGFloat>(0.0, NSMinY(line) + view.textContainerOrigin.y - 8.0));
        [clip scrollToPoint:NSMakePoint(0.0, y)];
        [view.enclosingScrollView reflectScrolledClipView:clip];
    });

    NSWindow* parent = anchor.window;
    __weak NSWindow* weakSheet = sheet;
    if (parent) {
        onAction(done, ^{
            NSWindow* s = weakSheet;
            if (s) [s.sheetParent endSheet:s];
        });
        dialogOpened(sheet, anchor);
        [parent beginSheet:sheet completionHandler:nil];
    } else {
        onAction(done, ^{
            [NSApp stopModal];
            [weakSheet orderOut:nil];
        });
        [sheet center];
        [NSApp runModalForWindow:sheet];
    }
}

} // namespace kathos::ui
