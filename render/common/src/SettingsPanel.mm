//
//  SettingsPanel.mm
//  kathos-render
//
//  Each section of the form is a card: its heading, then the rows, each
//  with its label above the control and its explanation below. The cards
//  flow into up to three columns, as many as the window's width fits.
//

#import "kathos/render/SettingsPanel.h"

#import "kathos/render/Logo.h"
#import "kathos/render/ThemeColor.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <limits>
#include <vector>

using kathos::ui::Row;
// Stored colours are Display P3, matching how the views draw them.
using kathos::ui::argbFromColor;
using kathos::ui::colorFromARGB;

namespace {
    constexpr CGFloat kHeaderHeight = 40.0;
    constexpr CGFloat kLockupHeight = 24.0;   // as the brand README specifies
    constexpr CGFloat kMargin = 16.0;
    constexpr CGFloat kCardGap = 14.0;          // between cards, both ways
    constexpr CGFloat kCardPadding = 14.0;
    constexpr CGFloat kCardMinWidth = 290.0;    // a column per this much width
    constexpr CGFloat kCardMaxWidth = 400.0;
    constexpr int kMaxColumns = 3;
    constexpr CGFloat kRowSpacing = 12.0;
    constexpr CGFloat kHelpIndent = 20.0;       // under a checkbox's title
    constexpr CGFloat kColorLabelWidth = 92.0;
    constexpr CGFloat kColorColumnWidth = 80.0;
    constexpr CGFloat kValueWidth = 90.0;

    NSString *str(const std::string &s) {
        NSString *r = [NSString stringWithUTF8String:s.c_str()];
        return r ? r : @"";
    }

    NSFont *smallFont() { return [NSFont systemFontOfSize:NSFont.smallSystemFontSize]; }

    // A row's name, above its control.
    NSTextField *makeLabel(NSString *text) {
        NSTextField *l = [NSTextField labelWithString:text];
        l.font = [NSFont systemFontOfSize:NSFont.systemFontSize];
        l.textColor = NSColor.labelColor;
        l.lineBreakMode = NSLineBreakByTruncatingTail;
        [l setContentCompressionResistancePriority:NSLayoutPriorityDefaultLow
                                    forOrientation:NSLayoutConstraintOrientationHorizontal];
        return l;
    }

    NSTextField *makeCaption(NSString *text) {
        NSTextField *l = [NSTextField labelWithString:text];
        l.font = smallFont();
        l.textColor = NSColor.secondaryLabelColor;
        return l;
    }

    NSTextField *makeHelp(NSString *text) {
        NSTextField *h = [NSTextField wrappingLabelWithString:text];
        h.font = smallFont();
        h.textColor = NSColor.secondaryLabelColor;
        h.selectable = NO;
        [h setContentHuggingPriority:NSLayoutPriorityDefaultLow forOrientation:NSLayoutConstraintOrientationHorizontal];
        return h;
    }

    // Make `view`, added to `stack`, as wide as the stack.
    void fillWidth(NSStackView *stack, NSView *view) {
        [view.widthAnchor constraintEqualToAnchor:stack.widthAnchor].active = YES;
    }

    // Every part as wide as the stack, from the leading edge.
    NSStackView *vstack(NSArray<NSView *> *views, CGFloat spacing) {
        NSStackView *s = [NSStackView stackViewWithViews:views];
        s.orientation = NSUserInterfaceLayoutOrientationVertical;
        s.alignment = NSLayoutAttributeLeading;
        s.spacing = spacing;
        for (NSView *v in views) fillWidth(s, v);
        return s;
    }

    NSStackView *hstack(NSArray<NSView *> *views, CGFloat spacing) {
        NSStackView *s = [NSStackView stackViewWithViews:views];
        s.orientation = NSUserInterfaceLayoutOrientationHorizontal;
        s.alignment = NSLayoutAttributeCenterY;
        s.spacing = spacing;
        return s;
    }

    // A label stretched to push what follows it to the trailing edge.
    NSStackView *spread(NSTextField *label, NSView *trailing) {
        [label setContentHuggingPriority:NSLayoutPriorityDefaultLow forOrientation:NSLayoutConstraintOrientationHorizontal];
        NSStackView *s = hstack(@[label, trailing], 8.0);
        s.distribution = NSStackViewDistributionFill;
        return s;
    }

    NSColorWell *makeWell(NSInteger tag, NSString *tip) {
        NSColorWell *w = [[NSColorWell alloc] initWithFrame:NSMakeRect(0, 0, 36, 20)];
        if (@available(macOS 13.0, *)) w.colorWellStyle = NSColorWellStyleMinimal;
        w.tag = tag;
        w.toolTip = tip;
        [w.widthAnchor constraintEqualToConstant:36].active = YES;
        [w.heightAnchor constraintEqualToConstant:20].active = YES;
        return w;
    }

    // The controls of one row, kept for reload.
    struct RowControls {
        NSView *view = nil;            // the whole row, hidden with it
        NSControl *control = nil;      // popup, slider, checkbox, field, button
        NSTextField *valueLabel = nil; // slider value
        NSColorWell *lightWell = nil;
        NSColorWell *darkWell = nil;
        NSTextField *label = nil;
        NSTextField *help = nil;
        CGFloat helpIndent = 0.0;
        size_t card = 0;
    };

    struct Card {
        NSBox *box = nil;
        NSStackView *stack = nil;
        NSLayoutConstraint *width = nil;
        long section = -1;             // its Section row, if it has one
        bool lastColumn = false;       // the section's Row::lastColumn
    };
}

@interface KathosSettingsPanel ()
- (void)controlChanged:(id)sender;
- (void)colorChanged:(NSColorWell *)sender;
@end

// The cards' scrolling container: flipped so they start at the top.
@interface KathosFlippedView : NSView
@end
@implementation KathosFlippedView
- (BOOL)isFlipped { return YES; }
@end

@implementation KathosSettingsPanel {
    kathos::ui::Form _form;
    std::vector<CGFloat> _cardHeights;   // measured, per card; -1 = not yet (see placeCardsInWidth)
    CGFloat _cardHeightsWidth;           // the inner width they were measured at
    std::vector<RowControls> _controls;
    std::vector<Card> _cards;
    NSVisualEffectView *_background;
    KathosLogoView *_lockup;
    NSTextField *_title;
    NSTextField *_versionLabel;
    NSButton *_presetsButton;
    NSButton *_doneButton;
    NSBox *_divider;
    NSScrollView *_scroll;
    KathosFlippedView *_document;
    NSInteger _trackingRow;   // slider in a drag, or -1
}

- (instancetype)initWithFrame:(NSRect)frame title:(NSString *)title {
    self = [super initWithFrame:frame];
    if (!self) return nil;
    _trackingRow = -1;
    _cardHeightsWidth = -1;

    _background = [[NSVisualEffectView alloc] initWithFrame:self.bounds];
    _background.material = NSVisualEffectMaterialWindowBackground;
    _background.blendingMode = NSVisualEffectBlendingModeWithinWindow;
    _background.state = NSVisualEffectStateActive;
    _background.autoresizingMask = NSViewWidthSizable | NSViewHeightSizable;
    [self addSubview:_background];

    _lockup = [[KathosLogoView alloc] initWithKind:kathos::ui::LogoKind::Lockup];
    _lockup.toolTip = @"About";
    [self addSubview:_lockup];

    _title = [NSTextField labelWithString:title];
    _title.font = [NSFont systemFontOfSize:NSFont.systemFontSize + 2 weight:NSFontWeightSemibold];
    _title.lineBreakMode = NSLineBreakByTruncatingTail;
    [self addSubview:_title];

    _versionLabel = [NSTextField labelWithString:@""];
    _versionLabel.font = [NSFont monospacedDigitSystemFontOfSize:NSFont.smallSystemFontSize weight:NSFontWeightRegular];
    _versionLabel.textColor = NSColor.secondaryLabelColor;
    [self addSubview:_versionLabel];

    _presetsButton = [NSButton buttonWithTitle:@"Presets" target:self action:@selector(showPresets:)];
    _presetsButton.controlSize = NSControlSizeSmall;
    _presetsButton.font = smallFont();
    _presetsButton.image = [NSImage imageWithSystemSymbolName:@"chevron.down" accessibilityDescription:nil];
    _presetsButton.imagePosition = NSImageTrailing;
    [self addSubview:_presetsButton];

    _doneButton = [NSButton buttonWithTitle:@"Done" target:self action:@selector(done:)];
    _doneButton.controlSize = NSControlSizeSmall;
    _doneButton.font = smallFont();
    _doneButton.keyEquivalent = @"\r";
    [self addSubview:_doneButton];

    _divider = [[NSBox alloc] initWithFrame:NSZeroRect];
    _divider.boxType = NSBoxSeparator;
    [self addSubview:_divider];

    _scroll = [[NSScrollView alloc] initWithFrame:NSZeroRect];
    _scroll.hasVerticalScroller = YES;
    _scroll.autohidesScrollers = YES;
    _scroll.drawsBackground = NO;
    _scroll.borderType = NSNoBorder;
    _document = [[KathosFlippedView alloc] initWithFrame:NSZeroRect];
    _scroll.documentView = _document;
    [self addSubview:_scroll];
    return self;
}

- (BOOL)isFlipped { return YES; }

- (void)setVersion:(NSString *)version {
    _version = [version copy];
    _versionLabel.stringValue = version ? version : @"";
    [self setNeedsLayout:YES];
}

- (void)setLogoLightColor:(uint32_t)light darkColor:(uint32_t)dark {
    _lockup.lightColor = light;
    _lockup.darkColor = dark;
}

- (void)setOnLogoClick:(void (^)(void))onLogoClick {
    _onLogoClick = [onLogoClick copy];
    _lockup.onClick = _onLogoClick;
    [self.window invalidateCursorRectsForView:_lockup];
}

// Clicks stop here instead of reaching the analyzer underneath.
- (void)mouseDown:(NSEvent *)event {}
- (void)rightMouseDown:(NSEvent *)event {}

#pragma mark - Building

- (Card)makeCardWithTitle:(NSString *)title {
    Card card;
    NSBox *box = [[NSBox alloc] initWithFrame:NSZeroRect];
    box.boxType = NSBoxCustom;
    box.titlePosition = NSNoTitle;
    box.cornerRadius = 8.0;
    box.borderWidth = 1.0;
    box.borderColor = NSColor.separatorColor;
    box.fillColor = [NSColor.labelColor colorWithAlphaComponent:0.035];
    box.contentViewMargins = NSZeroSize;

    NSStackView *stack = vstack(@[], kRowSpacing);
    stack.translatesAutoresizingMaskIntoConstraints = NO;
    if (title.length > 0) {
        NSTextField *heading = [NSTextField labelWithString:title.uppercaseString];
        heading.font = [NSFont systemFontOfSize:NSFont.smallSystemFontSize - 1 weight:NSFontWeightSemibold];
        heading.textColor = NSColor.secondaryLabelColor;
        [stack addArrangedSubview:heading];
        fillWidth(stack, heading);
        [stack setCustomSpacing:kRowSpacing - 2 afterView:heading];
    }
    NSView *content = box.contentView;
    [content addSubview:stack];
    [stack.topAnchor constraintEqualToAnchor:content.topAnchor constant:kCardPadding].active = YES;
    [stack.leadingAnchor constraintEqualToAnchor:content.leadingAnchor constant:kCardPadding].active = YES;
    card.width = [stack.widthAnchor constraintEqualToConstant:kCardMinWidth - 2 * kCardPadding];
    card.width.active = YES;
    card.box = box;
    card.stack = stack;
    return card;
}

// The same rows, controls and texts (the callbacks may differ).
static bool sameShape(const kathos::ui::Form &a, const kathos::ui::Form &b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i) {
        const Row &x = a[i], &y = b[i];
        if (x.kind != y.kind || x.label != y.label || x.help != y.help || x.choices != y.choices ||
            x.min != y.min || x.max != y.max || x.step != y.step || x.lastColumn != y.lastColumn) {
            return false;
        }
    }
    return true;
}

- (void)setForm:(kathos::ui::Form)form {
    // Opening the page again (every tab switch) usually brings the same
    // rows: keep the controls and only refresh their values. Building them
    // anew took most of the time a tab switch took.
    if (!_cards.empty() && sameShape(_form, form)) {
        _form = std::move(form);
        [self reload];
        return;
    }
    _form = std::move(form);
    _cardHeights.clear();
    _cardHeightsWidth = -1;   // new help labels need their width
    for (const Card &c : _cards) [c.box removeFromSuperview];
    _cards.clear();
    _controls.assign(_form.size(), RowControls{});

    for (size_t i = 0; i < _form.size(); ++i) {
        const Row &row = _form[i];
        RowControls &rc = _controls[i];
        const NSInteger tag = static_cast<NSInteger>(i);
        NSString *label = str(row.label);
        NSString *help = row.help.empty() ? nil : str(row.help);

        if (row.kind == Row::Kind::Section || _cards.empty()) {
            _cards.push_back([self makeCardWithTitle:row.kind == Row::Kind::Section ? label : @""]);
            if (row.kind == Row::Kind::Section) {
                _cards.back().section = static_cast<long>(i);
                _cards.back().lastColumn = row.lastColumn;
                rc.card = _cards.size() - 1;
                continue;
            }
        }
        rc.card = _cards.size() - 1;

        NSMutableArray<NSView *> *parts = [NSMutableArray array];
        switch (row.kind) {
            case Row::Kind::Section:
                break;
            case Row::Kind::Popup: {
                NSPopUpButton *p = [[NSPopUpButton alloc] initWithFrame:NSZeroRect pullsDown:NO];
                for (const auto &[title, value] : row.choices) {
                    [p addItemWithTitle:str(title)];
                    p.lastItem.tag = value;
                }
                rc.control = p;
                rc.label = makeLabel(label);
                [parts addObjectsFromArray:@[rc.label, p]];
                break;
            }
            case Row::Kind::Slider: {
                NSSlider *s = [NSSlider sliderWithValue:0 minValue:row.min maxValue:row.max
                                                 target:self action:@selector(controlChanged:)];
                s.controlSize = NSControlSizeSmall;
                s.continuous = YES;
                rc.label = makeLabel(label);
                rc.valueLabel = [NSTextField labelWithString:@""];
                rc.valueLabel.font = [NSFont monospacedDigitSystemFontOfSize:NSFont.systemFontSize
                                                                      weight:NSFontWeightRegular];
                rc.valueLabel.textColor = NSColor.secondaryLabelColor;
                rc.valueLabel.alignment = NSTextAlignmentRight;
                [rc.valueLabel.widthAnchor constraintGreaterThanOrEqualToConstant:kValueWidth].active = YES;
                [rc.valueLabel setContentHuggingPriority:NSLayoutPriorityRequired
                                          forOrientation:NSLayoutConstraintOrientationHorizontal];
                rc.control = s;
                [parts addObjectsFromArray:@[spread(rc.label, rc.valueLabel), s]];
                break;
            }
            case Row::Kind::Checkbox: {
                NSButton *b = [NSButton checkboxWithTitle:label target:self action:@selector(controlChanged:)];
                rc.control = b;
                rc.helpIndent = kHelpIndent;
                [parts addObject:b];
                break;
            }
            case Row::Kind::Number: {
                NSTextField *f = [NSTextField textFieldWithString:@""];
                f.font = [NSFont monospacedDigitSystemFontOfSize:NSFont.systemFontSize weight:NSFontWeightRegular];
                f.alignment = NSTextAlignmentRight;
                NSNumberFormatter *fmt = [[NSNumberFormatter alloc] init];
                fmt.allowsFloats = NO;
                fmt.minimum = @(row.min);
                fmt.maximum = @(row.max);
                f.formatter = fmt;
                f.cell.sendsActionOnEndEditing = YES;
                [f.widthAnchor constraintEqualToConstant:80].active = YES;
                rc.control = f;
                rc.label = makeLabel(label);
                [parts addObject:spread(rc.label, f)];
                break;
            }
            case Row::Kind::ColorPair:
            case Row::Kind::Color: {
                rc.label = makeLabel(label);
                rc.label.font = smallFont();
                // Below required: a card at its narrowest is 14 pt short of the
                // label and two columns, and the label gives that up rather than
                // breaking the row's constraints.
                NSLayoutConstraint *labelWidth = [rc.label.widthAnchor constraintEqualToConstant:kColorLabelWidth];
                labelWidth.priority = NSLayoutPriorityDefaultHigh - 1;
                labelWidth.active = YES;
                NSMutableArray<NSView *> *views = [NSMutableArray arrayWithObject:rc.label];
                if (row.kind == Row::Kind::ColorPair) {
                    rc.lightWell = makeWell(tag * 2, @"Used with the light appearance");
                    rc.darkWell = makeWell(tag * 2 + 1, @"Used with the dark appearance");
                    NSView *light = hstack(@[rc.lightWell, makeCaption(@"Light")], 6.0);
                    NSView *dark = hstack(@[rc.darkWell, makeCaption(@"Dark")], 6.0);
                    // Fixed columns, so the wells line up from row to row.
                    [light.widthAnchor constraintEqualToConstant:kColorColumnWidth].active = YES;
                    [dark.widthAnchor constraintEqualToConstant:kColorColumnWidth].active = YES;
                    [views addObjectsFromArray:@[light, dark]];
                } else {
                    rc.lightWell = makeWell(tag * 2, nil);
                    [views addObject:rc.lightWell];
                }
                for (NSColorWell *w in @[rc.lightWell, rc.darkWell ? rc.darkWell : rc.lightWell]) {
                    w.target = self;
                    w.action = @selector(colorChanged:);
                }
                NSView *rest = [[NSView alloc] initWithFrame:NSZeroRect];
                [rest setContentHuggingPriority:1 forOrientation:NSLayoutConstraintOrientationHorizontal];
                [views addObject:rest];
                NSStackView *line = hstack(views, 8.0);
                line.distribution = NSStackViewDistributionFill;
                [line setCustomSpacing:8.0 afterView:rc.label];
                [parts addObject:line];
                break;
            }
            case Row::Kind::Button: {
                NSButton *b = [NSButton buttonWithTitle:label target:self action:@selector(controlChanged:)];
                rc.control = b;
                [parts addObject:hstack(@[b], 0.0)];
                break;
            }
        }

        if (rc.control) {
            rc.control.tag = tag;
            rc.control.target = self;
            rc.control.action = @selector(controlChanged:);
        }
        if (help) {
            rc.help = makeHelp(help);
            if (rc.helpIndent > 0) {
                NSStackView *indented = hstack(@[rc.help], 0.0);
                indented.edgeInsets = NSEdgeInsetsMake(0, rc.helpIndent, 0, 0);
                [parts addObject:indented];
            } else {
                [parts addObject:rc.help];
            }
        }
        // Color rows sit close together, like a table.
        const bool colorRow = row.kind == Row::Kind::ColorPair || row.kind == Row::Kind::Color;
        NSStackView *rowView = vstack(parts, 4.0);
        rc.view = rowView;
        NSStackView *stack = _cards.back().stack;
        NSView *previous = stack.arrangedSubviews.lastObject;
        [stack addArrangedSubview:rowView];
        fillWidth(stack, rowView);
        const bool previousColor = i > 0 && (_form[i - 1].kind == Row::Kind::ColorPair ||
                                             _form[i - 1].kind == Row::Kind::Color);
        if (colorRow && previousColor && previous) [stack setCustomSpacing:6.0 afterView:previous];
    }
    for (const Card &c : _cards) [_document addSubview:c.box];
    [self reload];
    [self setNeedsLayout:YES];
}

#pragma mark - Layout

- (void)layout {
    [super layout];
    const NSRect b = self.bounds;
    _background.frame = b;

    const CGFloat buttonY = (kHeaderHeight - 22.0) / 2.0;
    [_doneButton sizeToFit];
    [_presetsButton sizeToFit];
    NSRect done = _doneButton.frame, presets = _presetsButton.frame;
    done.origin = NSMakePoint(NSMaxX(b) - kMargin + 4 - done.size.width, buttonY);
    presets.origin = NSMakePoint(NSMinX(done) - 6 - presets.size.width, buttonY);
    _doneButton.frame = done;
    _presetsButton.frame = presets;
    _presetsButton.hidden = self.presetMenu == nil;
    // Lockup, then the name and version on the lockup's text baseline area.
    const CGFloat right = (_presetsButton.hidden ? NSMinX(done) : NSMinX(presets)) - 8;
    const CGFloat lockupWidth = [_lockup widthForHeight:kLockupHeight];
    _lockup.frame = NSMakeRect(kMargin, (kHeaderHeight - kLockupHeight) / 2.0, lockupWidth, kLockupHeight);
    [_title sizeToFit];
    [_versionLabel sizeToFit];
    const CGFloat titleX = NSMaxX(_lockup.frame) + 8;
    const CGFloat titleW = std::max<CGFloat>(0, std::min(_title.frame.size.width, right - titleX));
    const CGFloat titleH = _title.frame.size.height;
    _title.frame = NSMakeRect(titleX, (kHeaderHeight - titleH) / 2.0, titleW, titleH);
    const CGFloat versionX = NSMaxX(_title.frame) + 6;
    const CGFloat versionH = _versionLabel.frame.size.height;
    // Sits on the title's baseline.
    const CGFloat versionY = NSMaxY(_title.frame) - versionH - (_title.font.descender - _versionLabel.font.descender);
    _versionLabel.frame = NSMakeRect(versionX, versionY, _versionLabel.frame.size.width, versionH);
    _versionLabel.hidden = NSMaxX(_versionLabel.frame) > right || _versionLabel.stringValue.length == 0;

    _divider.frame = NSMakeRect(0, kHeaderHeight - 1.0, b.size.width, 1.0);
    _scroll.frame = NSMakeRect(0, kHeaderHeight, b.size.width, std::max<CGFloat>(0, b.size.height - kHeaderHeight));
    [self layoutDocument];
}

- (void)layoutDocument {
    const CGFloat width = _scroll.contentSize.width;
    // A page not sized yet (a settings tab's first prepare runs before the
    // window gives it a frame) would squeeze every card to zero width and
    // break each row's constraints; the window's layout comes right after.
    if (_cards.empty() || width < 1) return;
    const CGFloat height = [self placeCardsInWidth:width];
    _document.frame = NSMakeRect(0, 0, width, std::max<CGFloat>(height, 0));
}

// The column of each card (`heights` in form order) that makes the tallest
// column as short as possible, with `gap` between cards in a column. Every
// arrangement is tried: the cards keep their form order within a column,
// the first one stays top left and those marked in `last` go in the last
// column; of equally good ones the first found (earlier cards in earlier
// columns) wins. Beyond a dozen cards, each simply goes into the shortest
// column.
static std::vector<int> balancedColumns(const std::vector<CGFloat> &heights, const std::vector<bool> &last,
                                        int columns, CGFloat gap) {
    const size_t n = heights.size();
    std::vector<int> best(n, 0);
    if (n == 0 || columns <= 1) return best;
    if (n > 12) {
        std::vector<CGFloat> col(static_cast<size_t>(columns), 0.0);
        for (size_t i = 0; i < n; ++i) {
            const auto at = last[i] ? col.end() - 1 : std::min_element(col.begin(), col.end());
            best[i] = static_cast<int>(at - col.begin());
            *at += heights[i] + gap;
        }
        return best;
    }
    std::vector<int> pick(n, 0);
    std::vector<CGFloat> col(static_cast<size_t>(columns), 0.0);
    CGFloat bestTallest = std::numeric_limits<CGFloat>::infinity();
    // col[c] is the column's height plus a trailing gap once it has a card.
    std::function<void(size_t, CGFloat)> place = [&](size_t i, CGFloat tallest) {
        if (tallest >= bestTallest) return;
        if (i == n) {
            bestTallest = tallest;
            best = pick;
            return;
        }
        const int first = last[i] ? columns - 1 : 0;
        const int end = last[i] ? columns : (i == 0 ? 1 : columns);
        for (int c = first; c < end; ++c) {
            const CGFloat before = col[static_cast<size_t>(c)];
            col[static_cast<size_t>(c)] = before + heights[i] + gap;
            pick[i] = c;
            place(i + 1, std::max(tallest, before + heights[i]));
            col[static_cast<size_t>(c)] = before;
        }
    };
    place(0, 0.0);
    return best;
}

// Cards in form order over as many columns (up to kMaxColumns) as fit at
// kCardMinWidth, arranged so the columns come out as even as they can.
// Returns the document's height.
- (CGFloat)placeCardsInWidth:(CGFloat)width {
    const CGFloat available = std::max<CGFloat>(0, width - 2 * kMargin);
    // No more columns than cards: a page of one or two cards sits centred.
    const int shown = static_cast<int>(std::count_if(_cards.begin(), _cards.end(), [](const Card &c) { return !c.box.hidden; }));
    const int fit = static_cast<int>((available + kCardGap) / (kCardMinWidth + kCardGap));
    const int columns = std::clamp(std::min(fit, shown), 1, kMaxColumns);
    const CGFloat cardWidth = std::floor(
        std::max<CGFloat>(0, std::min(kCardMaxWidth, (available - kCardGap * (columns - 1)) / columns)));
    const CGFloat total = columns * cardWidth + kCardGap * (columns - 1);
    const CGFloat left = std::floor(std::max<CGFloat>(kMargin, (width - total) / 2.0));
    const CGFloat inner = std::max<CGFloat>(0, cardWidth - 2 * kCardPadding);

    if (_cardHeightsWidth != inner) {
        for (const RowControls &rc : _controls) {
            if (rc.help) rc.help.preferredMaxLayoutWidth = std::max<CGFloat>(0, inner - rc.helpIndent);
        }
    }

    std::vector<const Card *> shownCards;
    std::vector<CGFloat> cardHeights;
    std::vector<bool> lastColumn;
    // Measuring a card (Auto Layout) is slow, and the window measures every
    // card on each frame of its resize animation: keep the heights until the
    // width or the shown rows change.
    if (_cardHeightsWidth != inner || _cardHeights.size() != _cards.size()) {
        _cardHeights.assign(_cards.size(), -1.0);
        _cardHeightsWidth = inner;
        for (const Card &c : _cards) c.width.constant = inner;
    }
    for (size_t k = 0; k < _cards.size(); ++k) {
        const Card &c = _cards[k];
        if (c.box.hidden) continue;
        if (_cardHeights[k] < 0) {
            c.width.constant = inner;
            _cardHeights[k] = std::ceil(c.stack.fittingSize.height) + 2 * kCardPadding;
        }
        shownCards.push_back(&c);
        cardHeights.push_back(_cardHeights[k]);
        lastColumn.push_back(c.lastColumn);
    }
    const std::vector<int> column = balancedColumns(cardHeights, lastColumn, columns, kCardGap);

    std::array<CGFloat, kMaxColumns> heights;
    heights.fill(kMargin - 4);
    for (size_t i = 0; i < shownCards.size(); ++i) {
        const int col = column[i];
        const CGFloat h = cardHeights[i];
        shownCards[i]->box.frame = NSMakeRect(left + col * (cardWidth + kCardGap), heights[col], cardWidth, h);
        heights[col] += h + kCardGap;
    }
    return *std::max_element(heights.begin(), heights.begin() + columns) - kCardGap + kMargin;
}

- (CGFloat)fittingHeightForWidth:(CGFloat)width {
    if (_cards.empty()) return kHeaderHeight;
    // The scroller takes room from the cards only where it is not overlaid.
    CGFloat contentWidth = width;
    if (NSScroller.preferredScrollerStyle == NSScrollerStyleLegacy) {
        contentWidth -= [NSScroller scrollerWidthForControlSize:NSControlSizeRegular
                                                  scrollerStyle:NSScrollerStyleLegacy];
    }
    return kHeaderHeight + std::ceil([self placeCardsInWidth:contentWidth]);
}

#pragma mark - Values

- (void)reload {
    std::vector<bool> cardShown(_cards.size(), false);
    bool shapeChanged = false;   // a row or card shown or hidden: heights change
    for (size_t i = 0; i < _form.size(); ++i) {
        const Row &row = _form[i];
        RowControls &rc = _controls[i];
        const bool visible = !row.visible || row.visible();
        const bool enabled = !row.enabled || row.enabled();
        if (row.kind == Row::Kind::Section) continue;
        if (rc.view.hidden != !visible) shapeChanged = true;
        rc.view.hidden = !visible;
        if (!visible) continue;
        cardShown[rc.card] = true;

        switch (row.kind) {
            case Row::Kind::Section:
            case Row::Kind::Button:
                break;
            case Row::Kind::Popup:
                [(NSPopUpButton *)rc.control selectItemWithTag:static_cast<NSInteger>(row.get())];
                break;
            case Row::Kind::Slider: {
                const double v = row.get();
                if (i != static_cast<size_t>(_trackingRow)) ((NSSlider *)rc.control).doubleValue = v;
                rc.valueLabel.stringValue = row.format ? str(row.format(v)) : [NSString stringWithFormat:@"%g", v];
                break;
            }
            case Row::Kind::Checkbox:
                ((NSButton *)rc.control).state = row.get() >= 0.5 ? NSControlStateValueOn : NSControlStateValueOff;
                break;
            case Row::Kind::Number:
                if (rc.control.currentEditor == nil) rc.control.integerValue = static_cast<NSInteger>(row.get());
                break;
            case Row::Kind::ColorPair:
                rc.lightWell.color = colorFromARGB(row.getLight());
                rc.darkWell.color = colorFromARGB(row.getDark());
                break;
            case Row::Kind::Color:
                rc.lightWell.color = colorFromARGB(row.getLight());
                break;
        }
        if (rc.control) rc.control.enabled = enabled;
        if (rc.lightWell) rc.lightWell.enabled = enabled;
        if (rc.darkWell) rc.darkWell.enabled = enabled;
        if (rc.label) rc.label.textColor = enabled ? NSColor.labelColor : NSColor.disabledControlTextColor;
        if (rc.valueLabel) rc.valueLabel.textColor = enabled ? NSColor.secondaryLabelColor : NSColor.tertiaryLabelColor;
        if (rc.help) rc.help.textColor = enabled ? NSColor.secondaryLabelColor : NSColor.tertiaryLabelColor;
    }
    // A card goes when its section is hidden or none of its rows shows.
    for (size_t c = 0; c < _cards.size(); ++c) {
        const long s = _cards[c].section;
        const bool sectionShown = s < 0 || !_form[static_cast<size_t>(s)].visible || _form[static_cast<size_t>(s)].visible();
        const bool hide = !(sectionShown && cardShown[c]);
        if (_cards[c].box.hidden != hide) shapeChanged = true;
        _cards[c].box.hidden = hide;
    }
    if (shapeChanged) _cardHeights.clear();
    [self layoutDocument];
}

- (void)edited {
    if (self.onChange) self.onChange();
    [self reload];
}

- (void)controlChanged:(id)sender {
    const NSInteger tag = [sender tag];
    if (tag < 0 || static_cast<size_t>(tag) >= _form.size()) return;
    const Row &row = _form[static_cast<size_t>(tag)];

    switch (row.kind) {
        case Row::Kind::Popup:
            row.set(static_cast<double>(((NSPopUpButton *)sender).selectedTag));
            break;
        case Row::Kind::Slider: {
            NSSlider *s = sender;
            double v = s.doubleValue;
            if (row.step > 0) v = row.min + std::round((v - row.min) / row.step) * row.step;
            // A drag is one edit: begin on its first change, end on mouse up.
            const NSEventType type = NSApp.currentEvent.type;
            const bool dragging = type == NSEventTypeLeftMouseDown || type == NSEventTypeLeftMouseDragged;
            if (_trackingRow != tag) {
                if (row.begin) row.begin();
                _trackingRow = dragging ? tag : -1;
                row.set(v);
                if (!dragging && row.end) row.end();
            } else {
                row.set(v);
                if (!dragging) {
                    _trackingRow = -1;
                    if (row.end) row.end();
                }
            }
            break;
        }
        case Row::Kind::Checkbox:
            if (row.begin) row.begin();
            row.set(((NSButton *)sender).state == NSControlStateValueOn ? 1.0 : 0.0);
            if (row.end) row.end();
            break;
        case Row::Kind::Button:
            row.set(1.0);
            break;
        case Row::Kind::Number:
            row.set(std::clamp(static_cast<double>(((NSTextField *)sender).integerValue), row.min, row.max));
            break;
        default:
            return;
    }
    [self edited];
}

- (void)colorChanged:(NSColorWell *)sender {
    const NSInteger index = sender.tag / 2;
    if (index < 0 || static_cast<size_t>(index) >= _form.size()) return;
    const Row &row = _form[static_cast<size_t>(index)];
    if (row.kind != Row::Kind::ColorPair && row.kind != Row::Kind::Color) return;
    const uint32_t argb = argbFromColor(sender.color);
    if (sender.tag % 2 == 0) row.setLight(argb);
    else row.setDark(argb);
    [self edited];
}

#pragma mark - Header

- (void)showPresets:(NSButton *)sender {
    if (!self.presetMenu) return;
    NSMenu *menu = self.presetMenu();
    [menu popUpMenuPositioningItem:nil atLocation:NSMakePoint(0, NSMaxY(sender.bounds) + 4) inView:sender];
}

- (void)done:(id)sender {
    // Close the shared color panel if one of our wells opened it.
    for (const RowControls &rc : _controls) {
        if (rc.lightWell.active) [rc.lightWell deactivate];
        if (rc.darkWell.active) [rc.darkWell deactivate];
    }
    [self.window makeFirstResponder:nil];
    if (self.onDone) self.onDone();
}

@end
