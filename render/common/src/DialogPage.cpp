//
//  DialogPage.cpp
//  kathos-render
//

#include "kathos/render/DialogPage.h"

#include "kathos/render/LogoOutline.h"
#include "kathos/render/TextBox.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace kathos::ui {

namespace {

constexpr double kWidth = 380.0, kMargin = 20.0;
constexpr double kMark = 64.0;
constexpr double kButtonHeight = 26.0, kMinButton = 76.0, kButtonGap = 8.0;
constexpr double kFieldHeight = 26.0;

const Font kTitle{13.0, Weight::Bold};

double lineHeight(const Font& font) { return Canvas::textSize("X", font).h; }

// Without its scheme.
std::string shownLink(const std::string& url) {
    const size_t at = url.find("://");
    return at == std::string::npos ? url : url.substr(at + 3);
}

} // namespace

DialogPage::DialogPage(PageHost& host, Dialog dialog, Colour brand,
                       std::function<void(size_t button, const std::string& typed)> answered)
    : _host(host), _dialog(std::move(dialog)), _brand(brand), _answered(std::move(answered)) {}

DialogPage::Layout DialogPage::layoutOf(const Dialog& dialog, double width) {
    Layout l;
    const double inner = width - 2.0 * kMargin;
    double y = kMargin;
    if (dialog.mark) {
        l.mark = {(width - kMark) / 2.0, y, kMark, kMark};
        y += kMark + 14.0;
    }
    l.title = {kMargin, y, inner, lineHeight(kTitle)};
    y += l.title.h + 8.0;

    for (size_t from = 0; from <= dialog.text.size();) {
        const size_t end = std::min(dialog.text.find('\n', from), dialog.text.size());
        const std::vector<std::string> lines = wrapText(dialog.text.substr(from, end - from), kSmallFont, inner);
        if (lines.empty()) l.lines.emplace_back();
        l.lines.insert(l.lines.end(), lines.begin(), lines.end());
        from = end + 1;
    }
    l.text = {kMargin, y, inner, static_cast<double>(l.lines.size()) * lineHeight(kSmallFont)};
    y += l.text.h;
    if (!dialog.link.empty()) {
        const double w = std::ceil(Canvas::textSize(shownLink(dialog.link), kSmallFont).w);
        l.link = {dialog.mark ? (width - w) / 2.0 : kMargin, y + 10.0, w, lineHeight(kSmallFont)};
        y = l.link.maxY();
    }
    if (dialog.field) {
        l.field = {kMargin, y + 12.0, inner, kFieldHeight};
        y = l.field.maxY();
    }

    y += 18.0;
    double x = width - kMargin;
    for (const std::string& title : dialog.buttons) {
        const double w = std::max(kMinButton, buttonWidth(title));
        x -= w;
        l.buttons.push_back({x, y, w, kButtonHeight});
        x -= kButtonGap;
    }
    l.height = y + kButtonHeight + kMargin;
    return l;
}

Size DialogPage::fittingSize(const Dialog& dialog) {
    double buttons = 2.0 * kMargin - kButtonGap;
    for (const std::string& title : dialog.buttons) buttons += std::max(kMinButton, buttonWidth(title)) + kButtonGap;
    const double width = std::max(kWidth, buttons);
    return {width, std::ceil(layoutOf(dialog, width).height)};
}

void DialogPage::shown() {
    if (!_dialog.field) return;
    _host.editText(_layout.field, _typed, false, [this](const std::string& typed, PageHost::Edit edit) {
        _typed = typed;
        if (edit == PageHost::Edit::Entered) accept();
    });
}

void DialogPage::setSize(Size size) {
    _size = size;
    _layout = layoutOf(_dialog, size.w);
}

int DialogPage::at(Point p) const {
    if (_layout.link.contains(p)) return kLink;
    for (size_t i = 0; i < _layout.buttons.size(); ++i) {
        if (_layout.buttons[i].contains(p)) return static_cast<int>(i);
    }
    return kNothing;
}

void DialogPage::press(Point p) {
    _pressed = at(p);
    _host.redraw();
}

void DialogPage::release(Point p) {
    const int pressed = std::exchange(_pressed, kNothing);
    hover(p);
    _host.redraw();
    if (pressed == kNothing || at(p) != pressed) return;
    if (pressed == kLink) _host.openLink(_dialog.link);
    else answer(pressed);
}

void DialogPage::hover(std::optional<Point> p) {
    const int now = p ? at(*p) : kNothing;
    if (now == _hovered) return;
    _hovered = now;
    _host.redraw();
}

void DialogPage::answer(int button) {
    if (button < 0) return;
    // Once: closing can bring another cancel().
    const auto answered = std::exchange(_answered, nullptr);
    _host.close();
    if (answered) answered(static_cast<size_t>(button), _typed);
}

void DialogPage::draw(Canvas& canvas, bool dark) {
    const PageColours colours(dark, _brand);
    const Align align = _dialog.mark ? Align::Centre : Align::Left;
    canvas.fillRect({0.0, 0.0, _size.w, _size.h}, colours.window);
    if (_dialog.mark) drawLogo(canvas, LogoKind::Mark, _layout.mark, colours.accent);
    drawInBox(canvas, _dialog.title, _layout.title, kTitle, colours.text, align);
    const double line = lineHeight(kSmallFont);
    Rect box{_layout.text.x, _layout.text.y, _layout.text.w, line};
    for (const std::string& text : _layout.lines) {
        drawInBox(canvas, text, box, kSmallFont, colours.secondary, align);
        box.y += line;
    }
    if (!_layout.link.empty()) {
        drawInBox(canvas, shownLink(_dialog.link), _layout.link, kSmallFont, colours.accent, Align::Left);
        if (_hovered == kLink) canvas.fillRect({_layout.link.x, _layout.link.maxY() - 1.0, _layout.link.w, 1.0}, colours.accent);
    }
    if (_dialog.field) drawField(canvas, _layout.field, {}, colours, {});
    for (size_t i = 0; i < _layout.buttons.size(); ++i) {
        const int index = static_cast<int>(i);
        ControlState state{true, _hovered == index, _pressed == index};
        state.primary = i == 0;
        drawButton(canvas, _layout.buttons[i], _dialog.buttons[i], colours, state);
    }
}

} // namespace kathos::ui
