//
//  PageWindow.cpp
//  kathos-render
//

#include "PageWindow.h"

#include "PopupMenu.h"

#include "kathos/render/ColourMix.h"
#include "kathos/render/Controls.h"

#include <commdlg.h>
#include <dwmapi.h>
#include <windowsx.h>

#include <algorithm>
#include <cmath>
#include <utility>

namespace kathos::ui {

namespace {

constexpr UINT kCloseMessage = WM_APP + 1;
constexpr UINT_PTR kCatchUpTimer = 1;
constexpr UINT kCatchUpMilliseconds = 10;
constexpr DWORD kExtendedStyle = WS_EX_TOOLWINDOW;
constexpr double kGapToOwner = 12.0, kLinePoints = 18.0;

RECT workAreaOf(HWND window) {
    MONITORINFO info{};
    info.cbSize = sizeof info;
    GetMonitorInfoW(MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST), &info);
    return info.rcWork;
}

double scaleOf(HWND window) {
    const UINT dpi = GetDpiForWindow(window);
    return dpi > 0 ? dpi / 96.0 : 1.0;
}

std::string textOf(HWND field) {
    std::wstring text(static_cast<size_t>(GetWindowTextLengthW(field)) + 1, L'\0');
    text.resize(static_cast<size_t>(GetWindowTextW(field, text.data(), static_cast<int>(text.size()))));
    return utf8(text);
}

COLORREF colourRef(const Colour& p3) {
    const Colour c = srgbFromP3(p3);
    const auto byte = [](double v) { return static_cast<BYTE>(std::lround(v * 255.0)); };
    return RGB(byte(c.r), byte(c.g), byte(c.b));
}

} // namespace

PageWindow::~PageWindow() {
    onClosed = nullptr;
    destroyWindow();
}

DWORD PageWindow::style() const {
    return WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_CLIPCHILDREN | (_options.resizable ? WS_THICKFRAME : 0);
}

int PageWindow::pixels(double points) const { return static_cast<int>(std::lround(points * _scale)); }

// --- Opening and closing ---

double PageWindow::widthOnScreen(HWND owner, double wanted) {
    const RECT area = workAreaOf(owner);
    return std::min(wanted, (area.right - area.left) / scaleOf(owner) - 2.0 * kGapToOwner);
}

// The window round `size` points of content, no larger than the screen.
RECT PageWindow::frameFor(Size size, const RECT& workArea) const {
    RECT frame{0, 0, pixels(size.w), pixels(size.h)};
    AdjustWindowRectExForDpi(&frame, style(), FALSE, kExtendedStyle, static_cast<UINT>(std::lround(_scale * 96.0)));
    const LONG w = std::min(frame.right - frame.left, workArea.right - workArea.left);
    const LONG h = std::min(frame.bottom - frame.top, workArea.bottom - workArea.top);
    return {0, 0, w, h};
}

// Right of the owner's window if that fits on its screen, else left of it, else
// over it; the tops aligned. A dialog goes over it.
void PageWindow::place(RECT& frame, const RECT& owner, const RECT& area) const {
    const LONG w = frame.right, h = frame.bottom, gap = pixels(kGapToOwner);
    LONG x = (owner.left + owner.right - w) / 2, y = _options.beside ? owner.top : (owner.top + owner.bottom - h) / 2;
    if (_options.beside) {
        if (owner.right + gap + w <= area.right) x = owner.right + gap;
        else if (owner.left - gap - w >= area.left) x = owner.left - gap - w;
    }
    x = std::clamp(x, area.left, std::max(area.left, area.right - w));
    y = std::clamp(y, area.top, std::max(area.top, area.bottom - h));
    frame = {x, y, x + w, y + h};
}

void PageWindow::open(Page& page, HWND owner, Size size) {
    _page = &page;
    if (_window) {
        resized();
        SetForegroundWindow(_window);
        return;
    }
    const HWND root = GetAncestor(owner, GA_ROOT);
    _scale = scaleOf(root);
    const RECT area = workAreaOf(root);
    RECT frame = _last;
    if (IsRectEmpty(&frame) || !MonitorFromRect(&frame, MONITOR_DEFAULTTONULL)) {
        RECT ownerFrame{};
        GetWindowRect(root, &ownerFrame);
        frame = frameFor(size, area);
        place(frame, ownerFrame, area);
    }
    CreateWindowExW(kExtendedStyle, WindowClass<PageWindow>::name().c_str(), wide(_options.title).c_str(), style(), frame.left,
                    frame.top, frame.right - frame.left, frame.bottom - frame.top, root, nullptr, thisModule(), this);
    if (!_window) return;
    _surface = std::make_unique<WindowSurface>(_window, WindowSurface::Kind::WithChildWindows);
    _scale = scaleOf(_window);
    showDark();
    resized();
    ShowWindow(_window, SW_SHOWNORMAL);
    SetFocus(_window);
    _page->shown();
}

void PageWindow::showPage(Page& page, const std::function<double(double width)>& fittingHeight) {
    endEdit(true, Edit::Left);
    _page = &page;
    RECT frame{}, content{};
    GetWindowRect(_window, &frame);
    GetClientRect(_window, &content);
    const RECT area = workAreaOf(_window);
    const RECT wanted = frameFor({content.right / _scale, fittingHeight(content.right / _scale)}, area);
    const LONG height = wanted.bottom, top = std::max(area.top, std::min(frame.top, area.bottom - height));
    SetWindowPos(_window, nullptr, frame.left, top, frame.right - frame.left, height, SWP_NOZORDER | SWP_NOACTIVATE);
    resized();
}

void PageWindow::dropPage() {
    destroyWindow();
    _page = nullptr;
}

void PageWindow::close() {
    if (_window) PostMessageW(_window, kCloseMessage, 0, 0);
}

void PageWindow::destroyWindow() {
    if (_window) DestroyWindow(_window);   // see WM_DESTROY
}

// The window is going.
void PageWindow::closed() {
    endEdit(false, Edit::Left);
    GetWindowRect(_window, &_last);
    SetWindowLongPtrW(_window, GWLP_USERDATA, 0);
    _surface.reset();
    _window = nullptr;
    _hovering = _dragging = _paintLater = false;
    // A copy: it may destroy this, and itself with it.
    if (const auto tell = onClosed) tell();
}

// Asked for at every edit: the system draws the title bar again each time.
void PageWindow::setDark(bool dark) {
    if (std::exchange(_dark, dark) != dark) showDark();
}

void PageWindow::showDark() {
    if (!_window) return;
    constexpr DWORD kUseImmersiveDarkMode = 20;   // DWMWA_USE_IMMERSIVE_DARK_MODE
    const BOOL on = _dark;
    DwmSetWindowAttribute(_window, kUseImmersiveDarkMode, &on, sizeof on);
    redraw();
}

// --- Drawing ---

void PageWindow::redraw() {
    if (_window) InvalidateRect(_window, nullptr, FALSE);
}

void PageWindow::resized() {
    const bool typing = _field.window && !_field.number;
    endEdit(true, Edit::Left);
    RECT area{};
    GetClientRect(_window, &area);
    _page->setSize({area.right / _scale, area.bottom / _scale});
    if (typing) _page->shown();   // the field again, at its new place
    redraw();
}

// Edits can come faster than the card draws them.
void PageWindow::paint() {
    if (!_surface) return;
    _paintLater = !_surface->show();
    if (!_paintLater) draw();
    if (!_surface->show()) SetTimer(_window, kCatchUpTimer, kCatchUpMilliseconds, nullptr);
    else if (_surface->failed()) redraw();
}

void PageWindow::draw() {
    RECT area{};
    GetClientRect(_window, &area);
    if (!_surface || !_surface->prepare(static_cast<UINT>(area.right), static_cast<UINT>(area.bottom))) return;
    _surface->drawToWindow();
    _surface->canvas().begin(area.bottom / _scale, _scale, false);
    {
        Canvas canvas(&_surface->canvas());
        _page->draw(canvas, _dark);
    }
    if (!_surface->finish(_surface->canvas().end())) redraw();
}

// --- What the page asks for ---

RECT PageWindow::onScreen(const Rect& box) const {
    RECT r{pixels(box.x), pixels(box.y), pixels(box.maxX()), pixels(box.maxY())};
    MapWindowPoints(_window, nullptr, reinterpret_cast<POINT*>(&r), 2);
    return r;
}

void PageWindow::showMenu(const Menu& menu, const Rect& box) {
    if (!_window) return;
    const std::weak_ptr<int> alive = _alive;
    const std::function<void()> run = chooseFrom(menu, _window, {}, onScreen(box));
    if (run && !alive.expired()) run();
}

void PageWindow::pickColour(uint32_t argb, std::function<void(uint32_t)> picked) {
    static COLORREF kept[16] = {};   // the dialog's own row of colours
    const COLORREF before = colourRef(Colour(argb));
    CHOOSECOLORW choice{};
    choice.lStructSize = sizeof choice;
    choice.hwndOwner = _window;
    choice.rgbResult = before;
    choice.lpCustColors = kept;
    choice.Flags = CC_RGBINIT | CC_FULLOPEN;
    const std::weak_ptr<int> alive = _alive;
    const BOOL chosen = ChooseColorW(&choice);
    if (!chosen || alive.expired() || choice.rgbResult == before) return;
    Colour srgb;
    srgb.r = GetRValue(choice.rgbResult) / 255.0;
    srgb.g = GetGValue(choice.rgbResult) / 255.0;
    srgb.b = GetBValue(choice.rgbResult) / 255.0;
    const Colour c = p3FromSrgb(srgb);
    const auto byte = [](double v) { return static_cast<uint32_t>(std::lround(v * 255.0)); };
    picked((argb & 0xFF000000u) | byte(c.r) << 16 | byte(c.g) << 8 | byte(c.b));
}

// A field of the system's, over the one the page draws.
void PageWindow::editText(const Rect& box, const std::string& text, bool number,
                          std::function<void(const std::string& text, Edit edit)> edited) {
    endEdit(true, Edit::Left);
    if (!_window) return;
    _field.number = number;
    _field.font = CreateFontW(-pixels(kPageFont.size), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                              OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
    const HDC dc = GetDC(_window);
    const HGDIOBJ old = SelectObject(dc, _field.font);
    TEXTMETRICW metrics{};
    GetTextMetricsW(dc, &metrics);
    SelectObject(dc, old);
    ReleaseDC(_window, dc);
    const Rect inside = box.inset(6.0, 2.0);
    const int height = std::min<int>(metrics.tmHeight, pixels(inside.h));
    _field.window = CreateWindowExW(0, L"EDIT", wide(text).c_str(),
                                    WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL | static_cast<DWORD>(number ? ES_RIGHT : ES_LEFT),
                                    pixels(inside.x), pixels(box.midY()) - height / 2, pixels(inside.w), height, _window,
                                    nullptr, thisModule(), nullptr);
    if (!_field.window) {
        endEdit(false, Edit::Left);
        return;
    }
    _field.edited = std::move(edited);
    SendMessageW(_field.window, WM_SETFONT, reinterpret_cast<WPARAM>(_field.font), FALSE);
    _field.procedure = reinterpret_cast<WNDPROC>(
        SetWindowLongPtrW(_field.window, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(&fieldProcedure)));
    SendMessageW(_field.window, EM_SETSEL, 0, -1);
    SetFocus(_field.window);
}

// The field goes; with `keep` what was typed counts.
void PageWindow::endEdit(bool keep, Edit edit) {
    if (!_field.window && !_field.font) return;
    // First out of the way: destroying it sends messages too.
    const Field ended = std::exchange(_field, {});
    std::string text;
    if (ended.window) {
        SetWindowLongPtrW(ended.window, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(ended.procedure));
        text = textOf(ended.window);
        DestroyWindow(ended.window);
    }
    if (ended.font) DeleteObject(ended.font);
    if (ended.background) DeleteObject(ended.background);
    if (keep && ended.edited) ended.edited(text, edit);
}

LRESULT CALLBACK PageWindow::fieldProcedure(HWND field, UINT message, WPARAM wParam, LPARAM lParam) {
    auto* self = reinterpret_cast<PageWindow*>(GetWindowLongPtrW(GetParent(field), GWLP_USERDATA));
    if (!self || self->_field.window != field) return DefWindowProcW(field, message, wParam, lParam);
    const WNDPROC system = self->_field.procedure;
    if (message == WM_KEYDOWN && wParam == VK_RETURN) {
        const HWND window = self->_window;
        self->endEdit(true, Edit::Entered);
        SetFocus(window);
        return 0;
    }
    if (message == WM_KEYDOWN && wParam == VK_ESCAPE) {
        // A number stays as it was; a dialog is cancelled.
        if (!self->_field.number) {
            self->_page->cancel();
            return 0;
        }
        const HWND window = self->_window;
        self->endEdit(false, Edit::Left);
        SetFocus(window);
        self->redraw();
        return 0;
    }
    // Or the field would beep at them.
    if (message == WM_CHAR && (wParam == VK_RETURN || wParam == VK_ESCAPE)) return 0;
    if (message == WM_KILLFOCUS && self->_field.number) {
        const LRESULT result = CallWindowProcW(system, field, message, wParam, lParam);
        self->endEdit(true, Edit::Left);
        return result;
    }
    return CallWindowProcW(system, field, message, wParam, lParam);
}

// --- Messages ---

Point PageWindow::pointAt(LPARAM position) const { return {GET_X_LPARAM(position) / _scale, GET_Y_LPARAM(position) / _scale}; }

void PageWindow::move(Point at) {
    if (_dragging) {
        _page->drag(at);
        return;
    }
    if (!_hovering) {
        // To be told when the mouse leaves.
        TRACKMOUSEEVENT track{sizeof track, TME_LEAVE, _window, 0};
        _hovering = TrackMouseEvent(&track);
    }
    _page->hover(at);
}

bool PageWindow::receive(UINT message, WPARAM wParam, LPARAM lParam, LRESULT& result) {
    result = 0;
    switch (message) {
        case kCloseMessage:
        case WM_CLOSE: destroyWindow(); return true;
        case WM_ERASEBKGND: result = 1; return true;
        case WM_PAINT:
            ValidateRect(_window, nullptr);
            paint();
            return true;
        case WM_TIMER:
            if (wParam != kCatchUpTimer) return false;
            if (!_surface || !_surface->show()) return true;
            KillTimer(_window, kCatchUpTimer);
            if (std::exchange(_paintLater, false)) redraw();
            return true;
        case WM_SIZE:
            if (wParam != SIZE_MINIMIZED && _page) resized();
            return true;
        case WM_GETMINMAXINFO: {
            if (_options.smallest.w <= 0.0) return false;
            const RECT least = frameFor(_options.smallest, workAreaOf(_window));
            reinterpret_cast<MINMAXINFO*>(lParam)->ptMinTrackSize = {least.right, least.bottom};
            return true;
        }
        case WM_DPICHANGED: {
            const RECT& r = *reinterpret_cast<const RECT*>(lParam);
            _scale = HIWORD(wParam) / 96.0;
            SetWindowPos(_window, nullptr, r.left, r.top, r.right - r.left, r.bottom - r.top, SWP_NOZORDER | SWP_NOACTIVATE);
            resized();
            return true;
        }
        case WM_LBUTTONDOWN:
        case WM_LBUTTONDBLCLK:
            if (_field.number) SetFocus(_window);   // the number typed counts
            SetCapture(_window);
            _dragging = true;
            _page->press(pointAt(lParam));
            return true;
        case WM_MOUSEMOVE: move(pointAt(lParam)); return true;
        case WM_LBUTTONUP:
            if (_dragging) {
                _dragging = false;
                ReleaseCapture();
                _page->release(pointAt(lParam));
            }
            return true;
        case WM_CAPTURECHANGED:
            // Taken away in the middle, as by a menu: the drag ends nowhere.
            if (std::exchange(_dragging, false)) _page->release({-1.0, -1.0});
            return true;
        case WM_MOUSELEAVE:
            _hovering = false;
            _page->hover(std::nullopt);
            return true;
        case WM_MOUSEWHEEL: {
            UINT lines = 3;
            SystemParametersInfoW(SPI_GETWHEELSCROLLLINES, 0, &lines, 0);
            endEdit(true, Edit::Left);
            _page->scroll(-GET_WHEEL_DELTA_WPARAM(wParam) / static_cast<double>(WHEEL_DELTA) * std::min(lines, 20u) * kLinePoints);
            return true;
        }
        case WM_SETCURSOR:
            if (LOWORD(lParam) != HTCLIENT || !_page->overLink() || reinterpret_cast<HWND>(wParam) != _window) return false;
            SetCursor(LoadCursorW(nullptr, reinterpret_cast<LPCWSTR>(IDC_HAND)));
            result = 1;
            return true;
        case WM_KEYDOWN:
            if (wParam == VK_ESCAPE) _page->cancel();
            else if (wParam == VK_RETURN) _page->accept();
            else return false;
            return true;
        case WM_ACTIVATE:
            // Back to where one was typing.
            if (LOWORD(wParam) == WA_INACTIVE || !_field.window) return false;
            SetFocus(_field.window);
            return true;
        case WM_COMMAND:
            if (reinterpret_cast<HWND>(lParam) != _field.window || HIWORD(wParam) != EN_CHANGE || !_field.edited) return false;
            _field.edited(textOf(_field.window), Edit::Changed);
            return true;
        case WM_CTLCOLOREDIT: {
            const PageColours colours(_dark, kWhite);
            // The page's field, over its card and its window.
            const Colour behind = mix(colours.window, colours.field.a, withAlpha(colours.field, 1.0));
            const auto dc = reinterpret_cast<HDC>(wParam);
            SetTextColor(dc, colourRef(mix(behind, colours.text.a, withAlpha(colours.text, 1.0))));
            SetBkColor(dc, colourRef(behind));
            if (!_field.background) _field.background = CreateSolidBrush(colourRef(behind));
            result = reinterpret_cast<LRESULT>(_field.background);
            return true;
        }
        default: return false;
    }
}

LRESULT CALLBACK PageWindow::procedure(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    if (message == WM_NCCREATE) {
        auto* created = static_cast<PageWindow*>(reinterpret_cast<CREATESTRUCTW*>(lParam)->lpCreateParams);
        created->_window = window;
        SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(created));
    }
    auto* self = reinterpret_cast<PageWindow*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    LRESULT result = 0;
    // Each of these can be the last thing `self` does.
    if (self && message == WM_DESTROY) self->closed();
    else if (self && self->receive(message, wParam, lParam, result)) return result;
    return DefWindowProcW(window, message, wParam, lParam);
}

} // namespace kathos::ui
