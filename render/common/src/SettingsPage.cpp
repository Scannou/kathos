//
//  SettingsPage.cpp
//  kathos-render
//

#include "kathos/render/SettingsPage.h"

#include "kathos/render/CardColumns.h"
#include "kathos/render/ColourMix.h"
#include "kathos/render/LogoOutline.h"
#include "kathos/render/TextBox.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <utility>

namespace kathos::ui {

namespace {

constexpr double kTabBarHeight = 36.0, kTabHeight = 22.0;
constexpr double kHeaderHeight = 40.0;
constexpr double kLockupHeight = 24.0;   // as the brand README specifies
constexpr double kMargin = 16.0;
constexpr double kCardGap = 14.0;        // between cards, both ways
constexpr double kCardPadding = 14.0;
constexpr double kCardMinWidth = 290.0;  // a column per this much width
constexpr double kCardMaxWidth = 400.0;
constexpr int kMaxColumns = 3;
constexpr double kRowSpacing = 12.0, kColourSpacing = 6.0;
constexpr double kPartSpacing = 4.0;     // label, control, help
constexpr double kHelpIndent = 22.0;     // under a checkbox's title
constexpr double kControlHeight = 24.0, kSliderHeight = 16.0, kCheckbox = 15.0;
constexpr double kValueWidth = 100.0, kFieldWidth = 80.0;
constexpr double kColourLabelWidth = 92.0, kColourColumnWidth = 88.0;
constexpr double kWellWidth = 36.0, kWellHeight = 20.0;
constexpr double kScrollBar = 10.0, kMinThumb = 30.0;

const Font kHeadingFont{10.0, Weight::Semibold};
const Font kTitleFont{15.0, Weight::Semibold};

double lineHeight(const Font& font) { return Canvas::textSize("X", font).h; }

std::string upper(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
    return s;
}

bool isColour(const Row& row) { return row.kind == Row::Kind::ColorPair || row.kind == Row::Kind::Color; }

} // namespace

SettingsPage::SettingsPage(PageHost& host, std::string title, std::string version)
    : _host(host), _title(std::move(title)), _version(std::move(version)) {}

void SettingsPage::setTabs(Tabs tabs) {
    _tabs = std::move(tabs);
    layout();
    _host.redraw();
}

void SettingsPage::setForm(Form form) {
    _form = std::move(form);
    _pressed = {};
    reload();
}

void SettingsPage::reload() {
    layout();
    _host.redraw();
}

void SettingsPage::setBrand(uint32_t light, uint32_t dark) {
    _brandLight = light;
    _brandDark = dark;
    _host.redraw();
}

// --- Layout ---

// Measuring text is slow, and every edit lays the page out again.
const std::vector<std::string>& SettingsPage::wrapped(const std::string& text, double width) const {
    WrappedText& kept = _wrapped[text];
    if (kept.width != width) kept = {width, wrapText(text, kSmallFont, width)};
    return kept.lines;
}

double SettingsPage::placeRow(PlacedRow& p, double top, double inner) const {
    const Row& row = rowOf(p.row);
    const double x = kCardPadding, right = x + inner, line = lineHeight(kPageFont);
    double y = top, indent = 0.0;
    switch (row.kind) {
        case Row::Kind::Section: break;
        case Row::Kind::Popup:
            p.label = {x, y, inner, line};
            p.control = p.hit = {x, y + line + kPartSpacing, inner, kControlHeight};
            y = p.control.maxY();
            break;
        case Row::Kind::Slider:
            p.label = {x, y, inner - kValueWidth, line};
            p.value = {right - kValueWidth, y, kValueWidth, line};
            p.control = p.hit = {x, y + line + kPartSpacing, inner, kSliderHeight};
            y = p.control.maxY();
            break;
        case Row::Kind::Checkbox: {
            p.control = {x, y + (line - kCheckbox) / 2.0, kCheckbox, kCheckbox};
            p.label = {x + kHelpIndent, y, inner - kHelpIndent, line};
            const double title = std::min(Canvas::textSize(row.label, kPageFont).w, p.label.w);
            p.hit = {x, y, kHelpIndent + title, line};
            indent = kHelpIndent;
            y += line;
            break;
        }
        case Row::Kind::Number:
            p.control = p.hit = {right - kFieldWidth, y, kFieldWidth, kControlHeight};
            p.label = {x, y, inner - kFieldWidth - 8.0, kControlHeight};
            y += kControlHeight;
            break;
        case Row::Kind::ColorPair:
        case Row::Kind::Color: {
            const double pair = 2.0 * kColourColumnWidth;
            const double label = std::min(kColourLabelWidth, inner - (row.kind == Row::Kind::ColorPair ? pair : kWellWidth) - 8.0);
            p.label = {x, y, label, kWellHeight};
            p.light = {x + label + 8.0, y, kWellWidth, kWellHeight};
            if (row.kind == Row::Kind::ColorPair) p.dark = p.light.offset(kColourColumnWidth, 0.0);
            y += kWellHeight;
            break;
        }
        case Row::Kind::Button:
            p.control = p.hit = {x, y, std::min(inner, buttonWidth(row.label)), kControlHeight};
            y += kControlHeight;
            break;
    }
    if (!row.help.empty()) {
        p.help = wrapped(row.help, inner - indent);
        p.helpAt = {x + indent, y + kPartSpacing};
        y = p.helpAt.y + static_cast<double>(p.help.size()) * lineHeight(kSmallFont);
    }
    return y;
}

SettingsPage::PlacedCard SettingsPage::placeCard(size_t& i, double inner) const {
    PlacedCard card;
    double y = kCardPadding;
    bool cardShown = true;
    if (rowOf(i).kind == Row::Kind::Section) {
        card.heading = upper(rowOf(i).label);
        card.lastColumn = rowOf(i).lastColumn;
        cardShown = rowShown(i);
        y += lineHeight(kHeadingFont) + kRowSpacing - 2.0;
        ++i;
    }
    const Row* previous = nullptr;
    for (; i < _form.size() && rowOf(i).kind != Row::Kind::Section; ++i) {
        if (!cardShown || !rowShown(i)) continue;
        // Color rows sit close together, like a table.
        if (previous) y += isColour(*previous) && isColour(rowOf(i)) ? kColourSpacing : kRowSpacing;
        PlacedRow placed;
        placed.row = i;
        y = placeRow(placed, y, inner);
        card.rows.push_back(std::move(placed));
        previous = &rowOf(i);
    }
    card.box.h = std::ceil(y + kCardPadding);
    return card;
}

SettingsPage::Document SettingsPage::placeDocument(double width) const {
    // No more columns than cards: a page of one or two cards sits centred.
    int sections = 0;
    bool counted = false, sectionShown = true;
    for (size_t i = 0; i < _form.size(); ++i) {
        if (rowOf(i).kind == Row::Kind::Section) {
            counted = false;
            sectionShown = rowShown(i);
        } else if (!counted && sectionShown && rowShown(i)) {
            counted = true;
            ++sections;
        }
    }
    Document d;
    if (sections == 0) return d;
    const double available = std::max(0.0, width - 2.0 * kMargin);
    const int fit = static_cast<int>((available + kCardGap) / (kCardMinWidth + kCardGap));
    const int columns = std::clamp(std::min(fit, sections), 1, kMaxColumns);
    const double cardWidth = std::floor(std::max(0.0, std::min(kCardMaxWidth, (available - kCardGap * (columns - 1)) / columns)));
    const double total = columns * cardWidth + kCardGap * (columns - 1);
    const double left = std::floor(std::max(kMargin, (width - total) / 2.0));

    std::vector<double> heights;
    std::vector<bool> last;
    for (size_t i = 0; i < _form.size();) {
        PlacedCard card = placeCard(i, std::max(0.0, cardWidth - 2.0 * kCardPadding));
        if (card.rows.empty()) continue;
        heights.push_back(card.box.h);
        last.push_back(card.lastColumn);
        d.cards.push_back(std::move(card));
    }
    const std::vector<int> column = balancedColumns(heights, last, columns, kCardGap);
    std::vector<double> bottom(static_cast<size_t>(columns), kMargin - 4.0);
    for (size_t c = 0; c < d.cards.size(); ++c) {
        double& y = bottom[static_cast<size_t>(column[c])];
        d.cards[c].box = {left + column[c] * (cardWidth + kCardGap), y, cardWidth, heights[c]};
        y += heights[c] + kCardGap;
    }
    d.height = *std::max_element(bottom.begin(), bottom.end()) - kCardGap + kMargin;
    return d;
}

double SettingsPage::fittingHeight(double width) { return bodyTop() + std::ceil(placeDocument(width).height); }

void SettingsPage::setSize(Size size) {
    _size = size;
    layout();
}

void SettingsPage::layout() {
    _document = placeDocument(_size.w);
    _scroll = std::clamp(_scroll, 0.0, maxScroll());

    _tabBoxes.clear();
    if (tabBarHeight() > 0.0) {
        double total = 0.0;
        for (const std::string& title : _tabs.titles) total += buttonWidth(title, kSmallFont);
        double x = std::round(std::max(0.0, (_size.w - total) / 2.0));
        for (const std::string& title : _tabs.titles) {
            const double w = buttonWidth(title, kSmallFont);
            _tabBoxes.push_back({x, (kTabBarHeight - kTabHeight) / 2.0, w, kTabHeight});
            x += w;
        }
    }

    constexpr double kButton = 22.0;
    const double top = tabBarHeight(), y = top + (kHeaderHeight - kButton) / 2.0;
    const double done = buttonWidth("Done", kSmallFont), presets = buttonWidth("Presets", kSmallFont, true);
    _done = {_size.w - kMargin - done, y, done, kButton};
    _presets = presetMenu ? Rect{_done.x - 6.0 - presets, y, presets, kButton} : Rect{};
    _logo = {kMargin, top + (kHeaderHeight - kLockupHeight) / 2.0, logoWidth(LogoKind::Lockup, kLockupHeight), kLockupHeight};
}

double SettingsPage::tabBarHeight() const { return _tabs.titles.size() > 1 ? kTabBarHeight : 0.0; }
double SettingsPage::bodyTop() const { return tabBarHeight() + kHeaderHeight; }
double SettingsPage::viewHeight() const { return std::max(0.0, _size.h - bodyTop()); }
double SettingsPage::maxScroll() const { return std::max(0.0, _document.height - viewHeight()); }

Rect SettingsPage::scrollThumb() const {
    if (maxScroll() <= 0.0) return {};
    const double view = viewHeight(), h = std::min(view, std::max(kMinThumb, view * view / _document.height));
    return {_size.w - kScrollBar, bodyTop() + (view - h) * _scroll / maxScroll(), kScrollBar, h};
}

// --- Mouse ---

SettingsPage::Target SettingsPage::at(Point p) const {
    using Kind = Target::Kind;
    for (size_t i = 0; i < _tabBoxes.size(); ++i) {
        if (_tabBoxes[i].contains(p)) return {Kind::Tab, i};
    }
    if (p.y < bodyTop()) {
        if (_done.contains(p)) return {Kind::Done};
        if (_presets.contains(p)) return {Kind::Presets};
        if (onAbout && _logo.contains(p)) return {Kind::Logo};
        return {};
    }
    if (maxScroll() > 0.0 && p.x >= _size.w - kScrollBar) return {Kind::ScrollBar};
    for (const PlacedCard& card : _document.cards) {
        const Point in{p.x - card.box.x, p.y - bodyTop() + _scroll - card.box.y};
        for (const PlacedRow& r : card.rows) {
            if (!rowEnabled(r.row)) continue;
            if (r.hit.contains(in)) return {Kind::Row, r.row};
            if (r.light.contains(in)) return {Kind::LightWell, r.row};
            if (r.dark.contains(in)) return {Kind::DarkWell, r.row};
        }
    }
    return {};
}

ControlState SettingsPage::stateOf(const Target& target, bool isEnabled) const {
    return {isEnabled, _hovered == target && _pressed.kind == Target::Kind::None, _pressed == target};
}

Rect SettingsPage::boxOf(const Target& target) const {
    for (const PlacedCard& card : _document.cards) {
        for (const PlacedRow& r : card.rows) {
            if (r.row != target.row) continue;
            const Rect& box = target.kind == Target::Kind::LightWell ? r.light : target.kind == Target::Kind::DarkWell ? r.dark : r.control;
            return box.offset(card.box.x, card.box.y + bodyTop() - _scroll);
        }
    }
    return {};
}

void SettingsPage::press(Point p) {
    using Kind = Target::Kind;
    _mouse = p;
    const Target target = at(p);
    _pressed = target;
    _host.redraw();
    if (target.kind == Kind::ScrollBar) {
        const Rect thumb = scrollThumb();
        // Beside the thumb: the thumb comes there.
        _grabbed = thumb.contains(p) ? p.y - thumb.y : thumb.h / 2.0;
        drag(p);
        return;
    }
    if (target.kind != Kind::Row) return;
    const Row& row = rowOf(target.row);
    if (row.kind == Row::Kind::Slider) {
        // A drag is one edit.
        if (row.begin) row.begin();
        slide(p);
    } else if (row.kind == Row::Kind::Popup || row.kind == Row::Kind::Number) {
        // These open at once.
        _pressed = {};
        act(target);
    }
}

void SettingsPage::drag(Point p) {
    _mouse = p;
    if (_pressed.kind == Target::Kind::ScrollBar) {
        const double view = viewHeight(), room = view - scrollThumb().h;
        if (room > 0.0) _scroll = std::clamp((p.y - bodyTop() - _grabbed) / room, 0.0, 1.0) * maxScroll();
        _host.redraw();
    } else if (_pressed.kind == Target::Kind::Row && rowOf(_pressed.row).kind == Row::Kind::Slider) {
        slide(p);
    }
}

void SettingsPage::release(Point p) {
    const Target pressed = std::exchange(_pressed, {});
    hover(p);
    _host.redraw();
    if (pressed.kind == Target::Kind::Row && rowOf(pressed.row).kind == Row::Kind::Slider) {
        const Row& row = rowOf(pressed.row);
        if (row.end) row.end();
        return;
    }
    if (pressed.kind != Target::Kind::None && at(p) == pressed) act(pressed);
}

void SettingsPage::hover(std::optional<Point> p) {
    _mouse = p;
    const Target now = p ? at(*p) : Target{};
    if (now == _hovered) return;
    _hovered = now;
    _host.redraw();
}

void SettingsPage::scroll(double points) {
    const double to = std::clamp(_scroll + points, 0.0, maxScroll());
    if (to == _scroll) return;
    _scroll = to;
    if (_mouse && _pressed.kind == Target::Kind::None) hover(_mouse);
    _host.redraw();
}

// --- Edits ---

void SettingsPage::edited() {
    if (onChange) onChange();
    reload();
}

void SettingsPage::slide(Point p) {
    const Row& row = rowOf(_pressed.row);
    const Rect box = boxOf(_pressed);
    const double length = box.w - 2.0 * kKnobRadius;
    if (length <= 0.0) return;
    double v = row.min + std::clamp((p.x - box.x - kKnobRadius) / length, 0.0, 1.0) * (row.max - row.min);
    if (row.step > 0.0) v = std::min(row.max, row.min + std::round((v - row.min) / row.step) * row.step);
    if (row.get && v == row.get()) return;
    row.set(v);
    edited();
}

void SettingsPage::act(const Target& target) {
    using Kind = Target::Kind;
    switch (target.kind) {
        case Kind::Tab: {
            const auto choose = _tabs.choose;   // it may set other tabs
            choose(target.row);
            return;
        }
        case Kind::Done: _host.close(); return;
        case Kind::Logo: onAbout(); return;
        case Kind::Presets: _host.showMenu(presetMenu(), _presets); return;
        case Kind::LightWell:
        case Kind::DarkWell: pickColour(target); return;
        case Kind::Row: break;
        default: return;
    }
    const size_t i = target.row;
    const Row& row = rowOf(i);
    if (row.kind == Row::Kind::Popup) {
        const int current = static_cast<int>(row.get());
        Menu menu;
        for (const auto& [title, value] : row.choices) {
            menu.push_back({title,
                            [this, i, v = value] {
                                if (i >= _form.size() || !_form[i].set) return;
                                _form[i].set(v);
                                edited();
                            },
                            value == current});
        }
        _host.showMenu(menu, boxOf(target));
    } else if (row.kind == Row::Kind::Number) {
        editNumber(i);
    } else {
        // A checkbox is one edit too; a button's row takes a 1.
        const double value = row.kind == Row::Kind::Checkbox && row.get() >= 0.5 ? 0.0 : 1.0;
        if (row.begin) row.begin();
        row.set(value);
        if (row.end) row.end();
        edited();
    }
}

void SettingsPage::editNumber(size_t i) {
    const std::string text = std::to_string(static_cast<long>(std::lround(rowOf(i).get())));
    _host.editText(boxOf({Target::Kind::Row, i}), text, true, [this, i](const std::string& typed, PageHost::Edit edit) {
        if (edit == PageHost::Edit::Changed || i >= _form.size() || _form[i].kind != Row::Kind::Number) return;
        char* end = nullptr;
        const double v = std::strtod(typed.c_str(), &end);
        if (end != typed.c_str()) _form[i].set(std::clamp(std::round(v), _form[i].min, _form[i].max));
        edited();
    });
}

void SettingsPage::pickColour(const Target& target) {
    const size_t i = target.row;
    const bool light = target.kind == Target::Kind::LightWell;
    const Row& row = rowOf(i);
    _host.pickColour(light ? row.getLight() : row.getDark(), [this, i, light](uint32_t argb) {
        if (i >= _form.size() || !isColour(_form[i])) return;
        if (light) _form[i].setLight(argb);
        else if (_form[i].setDark) _form[i].setDark(argb);
        edited();
    });
}

// --- Drawing ---

void SettingsPage::draw(Canvas& canvas, bool dark) {
    const Colour brand(dark ? _brandDark : _brandLight);
    const PageColours colours(dark, brand);
    canvas.fillRect({0.0, 0.0, _size.w, _size.h}, colours.window);
    {
        const Canvas::Scope scope(canvas);
        canvas.clip({0.0, bodyTop(), _size.w, viewHeight()});
        for (const PlacedCard& card : _document.cards) {
            const Rect box = card.box.offset(0.0, bodyTop() - _scroll);
            if (box.y < _size.h && box.maxY() > bodyTop()) drawCard(canvas, card, colours);
        }
        const Rect thumb = scrollThumb();
        if (!thumb.empty()) {
            const ControlState s = stateOf({Target::Kind::ScrollBar});
            canvas.addRoundedRect(thumb.inset(2.0, 2.0), kScrollBar / 2.0 - 2.0);
            canvas.fill(s.hover || s.pressed ? colours.secondary : colours.faint);
        }
    }
    drawTabs(canvas, colours);
    drawHeader(canvas, colours, brand);
}

void SettingsPage::drawTabs(Canvas& canvas, const PageColours& colours) const {
    if (_tabBoxes.empty()) return;
    const Rect all{_tabBoxes.front().x, _tabBoxes.front().y, _tabBoxes.back().maxX() - _tabBoxes.front().x, kTabHeight};
    canvas.addRoundedRect(all, 5.0);
    canvas.fill(colours.control);
    for (size_t i = 0; i < _tabBoxes.size(); ++i) {
        const bool selected = i == _tabs.selected;
        const ControlState state = stateOf({Target::Kind::Tab, i});
        if (selected || state.hover) {
            canvas.addRoundedRect(_tabBoxes[i], 5.0);
            canvas.fill(selected ? colours.accent : colours.controlHover);
        }
        const Colour ink = selected ? inkOn(colours.accent) : state.hover ? colours.text : colours.secondary;
        drawInBox(canvas, _tabs.titles[i], _tabBoxes[i], kSmallFont, ink);
    }
}

void SettingsPage::drawHeader(Canvas& canvas, const PageColours& colours, Colour brand) const {
    drawLogo(canvas, LogoKind::Lockup, _logo, withAlpha(brand, 1.0));
    drawButton(canvas, _done, "Done", colours, stateOf({Target::Kind::Done}), kSmallFont);
    if (!_presets.empty()) drawButton(canvas, _presets, "Presets", colours, stateOf({Target::Kind::Presets}), kSmallFont, true);

    // The name, and the version on its baseline, as far as there is room.
    const double x = _logo.maxX() + 8.0, right = (_presets.empty() ? _done.x : _presets.x) - 8.0;
    if (x < right) {
        const std::vector<TextRun> name{{shortened(_title, kTitleFont, right - x), kTitleFont, colours.text}};
        std::vector<TextRun> both = name;
        both.push_back({"  v" + _version, kSmallFont, colours.secondary});
        const Rect box{x, tabBarHeight(), right - x, kHeaderHeight};
        if (!drawIfFits(canvas, both, box, Align::Left)) drawIfFits(canvas, name, box, Align::Left);
    }
    canvas.fillRect({0.0, bodyTop() - 1.0, _size.w, 1.0}, colours.line);
}

void SettingsPage::drawCard(Canvas& canvas, const PlacedCard& card, const PageColours& colours) const {
    const Rect box = card.box.offset(0.0, bodyTop() - _scroll);
    canvas.addRoundedRect(box, 8.0);
    canvas.fill(colours.card);
    canvas.addRoundedRect(box.inset(0.5, 0.5), 7.5);
    canvas.stroke({colours.line});
    if (!card.heading.empty()) {
        canvas.drawText(card.heading, {box.x + kCardPadding, box.y + kCardPadding}, kHeadingFont, colours.secondary);
    }
    for (const PlacedRow& row : card.rows) {
        PlacedRow p = row;
        for (Rect* r : {&p.label, &p.value, &p.control, &p.light, &p.dark}) {
            if (!r->empty()) *r = r->offset(box.x, box.y);
        }
        p.helpAt = {p.helpAt.x + box.x, p.helpAt.y + box.y};
        drawRow(canvas, p, colours);
    }
}

void SettingsPage::drawRow(Canvas& canvas, const PlacedRow& p, const PageColours& colours) const {
    const Row& row = rowOf(p.row);
    const bool on = rowEnabled(p.row);
    const ControlState state = stateOf({Target::Kind::Row, p.row}, on);
    const Colour ink = on ? colours.text : colours.faint, soft = on ? colours.secondary : colours.faint;
    if (row.kind != Row::Kind::Button) {
        const Font& font = isColour(row) ? kSmallFont : kPageFont;
        drawInBox(canvas, shortened(row.label, font, p.label.w), p.label, font, ink, Align::Left);
    }
    switch (row.kind) {
        case Row::Kind::Section: break;
        case Row::Kind::Popup: {
            const int current = static_cast<int>(row.get());
            const auto chosen = std::find_if(row.choices.begin(), row.choices.end(), [&](const auto& c) { return c.second == current; });
            drawPopup(canvas, p.control, chosen == row.choices.end() ? std::string() : chosen->first, colours, state);
            break;
        }
        case Row::Kind::Slider: {
            const double v = row.get();
            Font font = kPageFont;
            font.tabularDigits = true;
            char plain[32];
            std::snprintf(plain, sizeof plain, "%g", v);
            drawInBox(canvas, row.format ? row.format(v) : plain, p.value, font, soft, Align::Right);
            drawSlider(canvas, p.control, row.max > row.min ? (v - row.min) / (row.max - row.min) : 0.0, colours, state);
            break;
        }
        case Row::Kind::Checkbox: drawCheckbox(canvas, p.control, row.get() >= 0.5, colours, state); break;
        case Row::Kind::Number:
            drawField(canvas, p.control, std::to_string(static_cast<long>(std::lround(row.get()))), colours, state);
            break;
        case Row::Kind::ColorPair:
        case Row::Kind::Color:
            drawColourWell(canvas, p.light, Colour(row.getLight()), colours, stateOf({Target::Kind::LightWell, p.row}, on));
            if (!p.dark.empty()) {
                drawColourWell(canvas, p.dark, Colour(row.getDark()), colours, stateOf({Target::Kind::DarkWell, p.row}, on));
                const double room = kColourColumnWidth - kWellWidth - 6.0;
                drawInBox(canvas, "Light", {p.light.maxX() + 6.0, p.light.y, room, p.light.h}, kSmallFont, soft, Align::Left);
                drawInBox(canvas, "Dark", {p.dark.maxX() + 6.0, p.dark.y, room, p.dark.h}, kSmallFont, soft, Align::Left);
            }
            break;
        case Row::Kind::Button: drawButton(canvas, p.control, row.label, colours, state); break;
    }
    double y = p.helpAt.y;
    const double line = lineHeight(kSmallFont);
    for (const std::string& text : p.help) {
        canvas.drawText(text, {p.helpAt.x, y}, kSmallFont, soft);
        y += line;
    }
}

} // namespace kathos::ui
