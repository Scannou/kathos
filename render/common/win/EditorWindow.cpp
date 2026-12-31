//
//  EditorWindow.cpp
//  kathos-render
//

#include "EditorWindow.h"

#include "PopupMenu.h"

#include <kathos/core/DenormalGuard.h>

#include <windowsx.h>

#include <cmath>
#include <utility>

namespace kathos::ui {

namespace {

constexpr UINT kFrameMessage = WM_APP + 1;
constexpr double kAppearanceCheckSeconds = 1.0;

} // namespace

// Three diagonal ridges, as on a window's size box.
void drawGrip(Canvas& canvas, Size size, bool dark, bool active) {
    for (const double d : {4.0, 8.0, 12.0}) {
        canvas.moveTo({size.w - d, size.h - 2.0});
        canvas.lineTo({size.w - 2.0, size.h - d});
    }
    canvas.stroke({Colour(dark ? 0xFFFFFFFFu : 0xFF000000u, active ? 0.7 : 0.35)});
}

EditorWindow::EditorWindow(EditorClient& client, WindowContent& content, Size size, const EditorInfo& info)
    : _client(client), _content(content), _info(info), _size(size),
      _dialogs([this] { return brand(); }, [this] { return dark(); }) {}

EditorWindow::~EditorWindow() {
    if (_inMenu) EndMenu();
    _alive.reset();
    _dialogs.close();
    if (_settingsPage) settings().remove(*_settingsPage);
    closeWindow();
}

int EditorWindow::pixels(double points) const { return static_cast<int>(std::lround(points * _scale)); }

// --- The window ---

bool EditorWindow::attach(HWND parent) {
    if (!parent) return false;
    // The host moves the editor to another window of its own.
    if (_window) closeWindow();
    CreateWindowExW(0, WindowClass<EditorWindow>::name().c_str(), wide(_info.title).c_str(),
                    WS_CHILD | WS_CLIPSIBLINGS | WS_CLIPCHILDREN, _corner.x, _corner.y, pixels(_size.w), pixels(_size.h), parent,
                    nullptr, thisModule(), this);
    if (!_window) return false;
    _surface = std::make_unique<WindowSurface>(_window, WindowSurface::Kind::Animated);
    placeContent();
    showWindow();
    return true;
}

void EditorWindow::closeWindow() {
    _clock.reset();
    _surface.reset();
    if (!_window) return;
    const HWND closing = _window;
    forgetWindow();
    DestroyWindow(closing);
}

void EditorWindow::forgetWindow() {
    SetWindowLongPtrW(_window, GWLP_USERDATA, 0);
    _window = nullptr;
    _drag.reset();
    _mouseInside = _overGrip = _contentPressed = _overDragged = false;
    _overButton.reset();
    _pressedButton.reset();
}

// Frames only come while the editor is shown. Hidden, its settings go too.
void EditorWindow::showWindow() {
    if (!_visible && _settingsPage && settings().isShowing(*_settingsPage)) settings().close();
    if (!_window) return;
    ShowWindow(_window, _visible ? SW_SHOWNA : SW_HIDE);
    if (!_visible) _clock.reset();
    else if (!_clock && !_pane) _clock = std::make_unique<FrameClock>(_window, kFrameMessage);
}

void EditorWindow::setVisible(bool visible) {
    _visible = visible;
    showWindow();
}

void EditorWindow::setSize(Size size) {
    _size = size;
    resizeWindow();
}

void EditorWindow::setScale(double scale) {
    _scale = scale;
    resizeWindow();
}

void EditorWindow::setPlace(POINT corner, Size size) {
    if (corner.x == _corner.x && corner.y == _corner.y && size.w == _size.w && size.h == _size.h) return;
    _corner = corner;
    _size = size;
    resizeWindow();
}

void EditorWindow::resizeWindow() {
    placeContent();
    if (!_window) return;
    SetWindowPos(_window, nullptr, _corner.x, _corner.y, pixels(_size.w), pixels(_size.h), SWP_NOZORDER | SWP_NOACTIVATE);
    // At once, or the window shows the old picture at the new size.
    draw();
    showFrame();
}

// --- Appearance ---

bool EditorWindow::dark() const { return _appearance == AppearanceAuto ? _systemDark : _appearance == AppearanceDark; }
Colour EditorWindow::brand() const { return Colour(dark() ? _brandDark : _brandLight); }

void EditorWindow::placeContent() {
    _content.place({_size, _scale, dark()});
    _toolbar.place(_size, _toolbarInsetRight);
    _content.setToolbar(toolbarShown() ? _toolbar.box() : Rect{});
    if (_settingsPage) settings().updateAppearance();
    _dialogs.updateAppearance();
    _stale = true;
}

// Windows tells top-level windows of a change, which this is not.
void EditorWindow::followSystem(double now) {
    if (_appearance != AppearanceAuto || now - _systemDarkAt < kAppearanceCheckSeconds) return;
    _systemDarkAt = now;
    const bool wasDark = std::exchange(_systemDark, systemIsDark());
    if (_systemDark != wasDark) placeContent();
}

void EditorWindow::setBrand(uint32_t light, uint32_t dark) {
    _brandLight = light;
    _brandDark = dark;
    if (_settingsPage) _settingsPage->setBrand(light, dark);
    _stale = true;
}

void EditorWindow::setAppearance(int appearance) {
    _appearance = appearance;
    placeContent();
}

// --- Drawing ---

void EditorWindow::frame(double now) {
    if (!_window || !IsWindowVisible(_window) || IsIconic(GetAncestor(_window, GA_ROOT))) return;
    followSystem(now);
    _content.followAlignment();
    {
        // The analyzers' filters and averages run down in here during silence.
        const DenormalGuard denormals;
        _client.frame(now);
    }
    if ((!_surface || _surface->show()) && (_stale || _content.needsDrawing())) draw();
}

void EditorWindow::showFrame() {
    if (!_surface) return;
    _surface->show();
    if (_surface->failed()) _stale = true;
}

void EditorWindow::draw() {
    RECT area{};
    GetClientRect(_window, &area);
    if (!_surface || !_surface->prepare(static_cast<UINT>(area.right), static_cast<UINT>(area.bottom))) return;
    _content.prepare(*_surface);
    _surface->drawToWindow();
    _surface->canvas().begin(_size.h, _scale, false);
    // Behind a theme with a see-through background.
    const float grey = dark() ? 0.12f : 0.93f;
    _surface->context()->Clear(D2D1_COLOR_F{grey, grey, grey, 1.0f});
    _content.draw(*_surface);
    {
        Canvas canvas(&_surface->canvas());
        if (!_pane || _inCorner) drawGrip(canvas, _size, dark(), _overGrip || _drag);
        if (toolbarShown()) _toolbar.draw(canvas, PageColours(dark(), brand()), _client.isFrozen(), _overButton);
    }
    _stale = !_surface->finish(_surface->canvas().end());
}

// --- Toolbar ---

bool EditorWindow::toolbarShown() const { return _mouseInside || _client.isFrozen(); }

// Whether it shows may have changed, and what.
void EditorWindow::updateToolbar() {
    _frozenShown = _client.isFrozen();
    _content.setToolbar(toolbarShown() ? _toolbar.box() : Rect{});
    _stale = true;
}

void EditorWindow::refresh() {
    if (_client.isFrozen() != _frozenShown) updateToolbar();
}

void EditorWindow::setToolbarInsetRight(double inset) {
    _toolbarInsetRight = inset;
    placeContent();
}

void EditorWindow::act(Toolbar::Button button) {
    switch (button) {
        case Toolbar::Button::Settings: showSettings(); break;
        case Toolbar::Button::Hide: _pane->hide(); break;
        case Toolbar::Button::Move: break;   // at the press
        case Toolbar::Button::Freeze:
            _client.toggleFreeze();
            updateToolbar();
            break;
    }
}

// --- In Kathos Suite ---

void EditorWindow::setPane(EditorPane pane) {
    _pane = std::move(pane);
    _clock.reset();
    _toolbar.setPanel(true, true);
    makeSettingsPage();
    placeContent();
}

void EditorWindow::setPaneState(bool canHide, bool inCorner) {
    _toolbar.setPanel(true, canHide);
    _inCorner = inCorner;
    _stale = true;
}

// --- Mouse ---

Point EditorWindow::pointAt(LPARAM position) const { return {GET_X_LPARAM(position) / _scale, GET_Y_LPARAM(position) / _scale}; }

POINT EditorWindow::onScreen(Point p) const {
    POINT out{pixels(p.x), pixels(p.y)};
    ClientToScreen(_window, &out);
    return out;
}

bool EditorWindow::onGrip(Point p) const { return !_pane && p.x >= _size.w - kGripSize && p.y >= _size.h - kGripSize; }

void EditorWindow::press(Point at) {
    if (_pane && _pane->press(onScreen(at))) return;
    _pressedButton = _toolbar.at(at);
    if (_pressedButton == Toolbar::Button::Move) {
        _pressedButton.reset();
        _pane->startMove();
        return;
    }
    if (_pressedButton) {
        SetCapture(_window);
        return;
    }
    if (!onGrip(at)) {
        _contentPressed = _content.press(at);
        if (_contentPressed) SetCapture(_window);
        return;
    }
    _drag = Drag{onScreen(at), _size};
    SetCapture(_window);
}

void EditorWindow::release(Point at) {
    const auto pressed = std::exchange(_pressedButton, std::nullopt);
    if (_drag || pressed || _contentPressed) ReleaseCapture();
    if (pressed && _toolbar.at(at) == pressed) act(*pressed);
}

void EditorWindow::move(Point at) {
    if (_contentPressed) {
        _content.drag(at);
    } else if (_drag) {
        const POINT now = onScreen(at);
        _client.requestResize({std::round(_drag->size.w + (now.x - _drag->from.x) / _scale),
                               std::round(_drag->size.h + (now.y - _drag->from.y) / _scale)});
    } else {
        hover(at);
    }
}

void EditorWindow::hover(Point at) {
    if (!_mouseInside) {
        // To be told when the mouse leaves the window.
        TRACKMOUSEEVENT track{sizeof track, TME_LEAVE, _window, 0};
        _mouseInside = TrackMouseEvent(&track);
        updateToolbar();
    }
    _paneCursor = _pane ? _pane->cursorAt(onScreen(at)) : nullptr;
    const auto button = _paneCursor ? std::nullopt : _toolbar.at(at);
    const bool grip = !button && onGrip(at);
    _overDragged = !button && !grip && !_paneCursor && _content.draggedAt(at);
    _content.hover(button || _paneCursor ? std::nullopt : std::optional<Point>(at));
    if (grip == _overGrip && button == _overButton) return;
    _overGrip = grip;
    _overButton = button;
    _stale = true;
}

void EditorWindow::mouseGone() {
    _mouseInside = _overGrip = _overDragged = false;
    _overButton.reset();
    _paneCursor = nullptr;
    _content.hover(std::nullopt);
    updateToolbar();
}

// --- Menu, settings, dialogs ---

void EditorWindow::showAbout(HWND over) { _dialogs.showAbout(_info, over); }

SettingsTabs& EditorWindow::settings() {
    if (_pane) return *_pane->settings;
    if (!_ownSettings) _ownSettings = std::make_unique<SettingsTabs>("Kathos " + _info.title + " Settings");
    return *_ownSettings;
}

void EditorWindow::makeSettingsPage() {
    if (_settingsPage) return;
    SettingsTabs& tabs = settings();
    _settingsPage = std::make_unique<SettingsPage>(tabs.host(), _info.title, _info.version);
    _settingsPage->onChange = [this] { _client.formEdited(); };
    _settingsPage->onAbout = [this] { showAbout(settings().window()); };
    _settingsPage->presetMenu = [this] {
        return presetMenu(_client.presetSource(), _dialogs.forPresets(settings().window()));
    };
    _settingsPage->setBrand(_brandLight, _brandDark);
    // Built afresh each time it is shown.
    tabs.add(*_settingsPage, _info.title, _pane ? _pane->order : 0, [this] { _settingsPage->setForm(_client.buildForm()); },
             [this] { return dark(); });
}

void EditorWindow::showSettings() {
    if (!_window) return;
    makeSettingsPage();
    settings().show(*_settingsPage, _window);
}

void EditorWindow::reloadSettings() {
    if (_settingsPage && settings().isShowing(*_settingsPage)) _settingsPage->reload();
}

void EditorWindow::showMenu() {
    Menu menu;
    menu.push_back({"About Kathos " + _info.title + "…", [this] { showAbout(_window); }});
    menu.push_back(menuLine());
    menu.push_back({"Freeze", [this] { act(Toolbar::Button::Freeze); }, _client.isFrozen()});
    menu.push_back(submenu(_pane ? _pane->presetsTitle : "Presets", presetMenu(_client.presetSource(), _dialogs.forPresets(_window))));
    menu.push_back(menuLine());
    menu.push_back({"Settings…", [this] { showSettings(); }});
    for (MenuItem& item : _client.menuItems()) menu.push_back(std::move(item));
    if (_pane) {
        for (MenuItem& item : _pane->items(_dialogs.forPresets(_window))) menu.push_back(std::move(item));
    }

    POINT at{};
    GetCursorPos(&at);
    const std::weak_ptr<int> alive = _alive;
    _inMenu = true;
    const std::function<void()> run = chooseFrom(menu, _window, at);
    if (alive.expired()) return;
    _inMenu = false;
    if (run) run();
}

// --- Messages ---

bool EditorWindow::receive(UINT message, LPARAM lParam) {
    switch (message) {
        case kFrameMessage:
            if (!_clock) return true;   // hidden since it was sent
            frame(_clock->time());
            showFrame();
            if (_clock) _clock->done();
            return true;
        case WM_ERASEBKGND: return true;
        case WM_PAINT:
            ValidateRect(_window, nullptr);
            draw();
            showFrame();
            return true;
        case WM_LBUTTONDOWN: press(pointAt(lParam)); return true;
        case WM_MOUSEMOVE: move(pointAt(lParam)); return true;
        case WM_LBUTTONUP: release(pointAt(lParam)); return true;
        case WM_CAPTURECHANGED:
            _drag.reset();
            _pressedButton.reset();
            if (std::exchange(_contentPressed, false)) _content.release();
            _stale = true;
            return true;
        case WM_RBUTTONUP: showMenu(); return true;
        case WM_MOUSELEAVE: mouseGone(); return true;
        case WM_SETCURSOR: {
            const LPCWSTR shape = _paneCursor ? _paneCursor
                                  : _overGrip || _drag ? reinterpret_cast<LPCWSTR>(IDC_SIZENWSE)
                                  : !_overDragged ? nullptr
                                  : reinterpret_cast<LPCWSTR>(_content.dragsUpDown() ? IDC_SIZENS : IDC_SIZEWE);
            if (LOWORD(lParam) != HTCLIENT || !shape) return false;
            SetCursor(LoadCursorW(nullptr, shape));
            return true;
        }
        default: return false;
    }
}

LRESULT CALLBACK EditorWindow::procedure(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    if (message == WM_NCCREATE) {
        auto* created = static_cast<EditorWindow*>(reinterpret_cast<CREATESTRUCTW*>(lParam)->lpCreateParams);
        created->_window = window;
        SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(created));
    }
    auto* self = reinterpret_cast<EditorWindow*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    if (self && message == WM_DESTROY) {
        // The host's window goes, and ours with it.
        self->_clock.reset();
        self->_surface.reset();
        self->forgetWindow();
    } else if (self && self->receive(message, lParam)) {
        return message == WM_ERASEBKGND || message == WM_SETCURSOR ? 1 : 0;
    }
    return DefWindowProcW(window, message, wParam, lParam);
}

} // namespace kathos::ui
