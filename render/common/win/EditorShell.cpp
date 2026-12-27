//
//  EditorShell.cpp
//  kathos-render
//
//  EditorShell on Windows: one child window in the host's, drawn once per
//  refresh of the screen when something changed, with the resize grip in its
//  corner. The toolbar, the menu, the settings and the dialogs are still to come.
//

#include "kathos/render/EditorShell.h"

#include "FrameClock.h"
#include "WindowContent.h"

#include <kathos/core/Appearance.h>
#include <kathos/core/DenormalGuard.h>

#include <windowsx.h>

#include <cmath>
#include <optional>
#include <string>

namespace kathos::ui {

namespace {

constexpr UINT kFrameMessage = WM_APP + 1;
constexpr double kGripSize = 16.0;
constexpr double kAppearanceCheckSeconds = 1.0;

HINSTANCE thisModule() {
    HMODULE module = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       reinterpret_cast<LPCWSTR>(&thisModule), &module);
    return module;
}

double seconds() {
    LARGE_INTEGER count, frequency;
    QueryPerformanceCounter(&count);
    QueryPerformanceFrequency(&frequency);
    return static_cast<double>(count.QuadPart) / static_cast<double>(frequency.QuadPart);
}

bool systemIsDark() {
    DWORD light = 1, size = sizeof light;
    RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
                 L"AppsUseLightTheme", RRF_RT_REG_DWORD, nullptr, &light, &size);
    return light == 0;
}

// The class of the editors' windows. The name is this module's own: a host
// loads several Kathos plugins, each with its own window procedure. It goes with
// the last editor, as the module may be unloaded after that.
class WindowClass {
public:
    explicit WindowClass(WNDPROC procedure) {
        if (_users++ > 0) return;
        WNDCLASSEXW c{};
        c.cbSize = sizeof c;
        c.lpfnWndProc = procedure;
        c.hInstance = thisModule();
        c.hCursor = LoadCursorW(nullptr, reinterpret_cast<LPCWSTR>(IDC_ARROW));
        const std::wstring n = name();
        c.lpszClassName = n.c_str();
        RegisterClassExW(&c);
    }
    ~WindowClass() {
        if (--_users == 0) UnregisterClassW(name().c_str(), thisModule());
    }
    WindowClass(const WindowClass&) = delete;
    WindowClass& operator=(const WindowClass&) = delete;

    static std::wstring name() {
        return L"KathosEditor" + std::to_wstring(reinterpret_cast<uintptr_t>(thisModule()));
    }

private:
    static inline int _users = 0;
};

} // namespace

struct EditorShell::Native {
    EditorClient& client;
    WindowContent& content;
    WindowClass windowClass{&Native::procedure};

    HWND window = nullptr;
    std::unique_ptr<WindowSurface> surface;   // these two while there is a window
    std::unique_ptr<FrameClock> clock;
    Size size;            // points
    double scale = 1.0;   // pixels per point
    bool visible = true;
    bool stale = true;    // the window has to be drawn whatever the content says

    int appearance = AppearanceAuto;
    bool systemDark = systemIsDark();
    double systemDarkAt = 0.0;

    // The grip, while it is dragged.
    struct Drag {
        POINT from;
        Size size;
    };
    std::optional<Drag> drag;
    bool overGrip = false;

    double toolbarInsetRight = 8.0;

    Native(EditorClient& c, WindowContent& shown, Size s) : client(c), content(shown), size(s) {}
    ~Native() { closeWindow(); }

    int pixels(double points) const { return static_cast<int>(std::lround(points * scale)); }

    // --- The window ---

    bool attach(HWND parent) {
        if (!parent) return false;
        // The host moves the editor to another window of its own.
        if (window) closeWindow();
        CreateWindowExW(0, WindowClass::name().c_str(), L"", WS_CHILD | WS_CLIPSIBLINGS | WS_CLIPCHILDREN, 0, 0,
                        pixels(size.w), pixels(size.h), parent, nullptr, thisModule(), this);
        if (!window) return false;
        surface = std::make_unique<WindowSurface>(window);
        stale = true;
        placeContent();
        showWindow();
        return true;
    }

    void closeWindow() {
        clock.reset();
        surface.reset();
        if (!window) return;
        const HWND closing = window;
        forgetWindow();
        DestroyWindow(closing);
    }

    void forgetWindow() {
        SetWindowLongPtrW(window, GWLP_USERDATA, 0);
        window = nullptr;
        drag.reset();
    }

    // Frames only come while the editor is shown.
    void showWindow() {
        if (!window) return;
        ShowWindow(window, visible ? SW_SHOWNA : SW_HIDE);
        if (!visible) clock.reset();
        else if (!clock) clock = std::make_unique<FrameClock>(window, kFrameMessage);
    }

    void resizeWindow() {
        placeContent();
        stale = true;
        if (!window) return;
        SetWindowPos(window, nullptr, 0, 0, pixels(size.w), pixels(size.h), SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
        // At once, or the window shows the old picture at the new size.
        draw();
    }

    // --- Appearance ---

    bool dark() const { return appearance == AppearanceAuto ? systemDark : appearance == AppearanceDark; }

    void placeContent() { content.place({size, scale, dark()}); }

    // Windows tells top-level windows of a change, which this is not.
    void followSystem(double now) {
        if (appearance != AppearanceAuto || now - systemDarkAt < kAppearanceCheckSeconds) return;
        systemDarkAt = now;
        const bool wasDark = systemDark;
        systemDark = systemIsDark();
        if (systemDark == wasDark) return;
        placeContent();
        stale = true;
    }

    // --- Drawing ---

    void frame() {
        if (IsWindowVisible(window) && !IsIconic(GetAncestor(window, GA_ROOT))) {
            const double now = seconds();
            followSystem(now);
            {
                // The analyzers' filters and averages run down in here during
                // silence.
                const DenormalGuard denormals;
                client.frame(now);
            }
            if (stale || content.needsDrawing()) draw();
        }
        if (clock) clock->done();
    }

    void draw() {
        RECT area{};
        GetClientRect(window, &area);
        if (!surface || !surface->prepare(static_cast<UINT>(area.right), static_cast<UINT>(area.bottom))) return;
        content.prepare(*surface);
        surface->drawToWindow();
        surface->canvas().begin(size.h, scale, false);
        // Behind a theme with a see-through background.
        const float grey = dark() ? 0.12f : 0.93f;
        surface->context()->Clear(D2D1_COLOR_F{grey, grey, grey, 1.0f});
        content.draw(*surface);
        drawGrip();
        stale = !surface->show(surface->canvas().end());
    }

    // Three diagonal ridges, as on a window's size box.
    void drawGrip() {
        Canvas canvas(&surface->canvas());
        const Colour colour(dark() ? 0xFFFFFFFFu : 0xFF000000u, overGrip || drag ? 0.7 : 0.35);
        for (const double d : {4.0, 8.0, 12.0}) {
            canvas.moveTo({size.w - d, size.h - 2.0});
            canvas.lineTo({size.w - 2.0, size.h - d});
        }
        Stroke stroke{colour};
        stroke.width = 1.0;
        canvas.stroke(stroke);
    }

    // --- Mouse ---

    Point pointAt(LPARAM position) const { return {GET_X_LPARAM(position) / scale, GET_Y_LPARAM(position) / scale}; }
    bool onGrip(Point p) const { return p.x >= size.w - kGripSize && p.y >= size.h - kGripSize; }

    void press(Point at) {
        if (!onGrip(at)) {
            content.press(at);
            return;
        }
        Drag begun{{}, size};
        GetCursorPos(&begun.from);
        drag = begun;
        SetCapture(window);
    }

    void move(Point at) {
        if (!drag) {
            hover(onGrip(at));
            return;
        }
        // On the screen, as the window changes under the mouse.
        POINT now{};
        GetCursorPos(&now);
        const Size wanted{std::round(drag->size.w + (now.x - drag->from.x) / scale),
                          std::round(drag->size.h + (now.y - drag->from.y) / scale)};
        client.requestResize(wanted);
    }

    void hover(bool grip) {
        if (grip == overGrip) return;
        overGrip = grip;
        stale = true;
        if (!grip) return;
        // To be told when the mouse leaves the window.
        TRACKMOUSEEVENT track{sizeof track, TME_LEAVE, window, 0};
        TrackMouseEvent(&track);
    }

    // --- Messages ---

    // Returns whether the message is dealt with.
    bool receive(UINT message, LPARAM lParam) {
        switch (message) {
            case kFrameMessage: frame(); return true;
            case WM_ERASEBKGND: return true;
            case WM_PAINT:
                ValidateRect(window, nullptr);
                draw();
                return true;
            case WM_LBUTTONDOWN: press(pointAt(lParam)); return true;
            case WM_MOUSEMOVE: move(pointAt(lParam)); return true;
            case WM_LBUTTONUP:
                if (drag) ReleaseCapture();
                return true;
            case WM_CAPTURECHANGED:
                drag.reset();
                stale = true;
                return true;
            case WM_MOUSELEAVE: hover(false); return true;
            case WM_SETCURSOR: {
                if (LOWORD(lParam) != HTCLIENT || !(overGrip || drag)) return false;
                SetCursor(LoadCursorW(nullptr, reinterpret_cast<LPCWSTR>(IDC_SIZENWSE)));
                return true;
            }
            default: return false;
        }
    }

    static LRESULT CALLBACK procedure(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
        if (message == WM_NCCREATE) {
            auto* created = static_cast<Native*>(reinterpret_cast<CREATESTRUCTW*>(lParam)->lpCreateParams);
            created->window = window;
            SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(created));
        }
        auto* shell = reinterpret_cast<Native*>(GetWindowLongPtrW(window, GWLP_USERDATA));
        if (shell && message == WM_DESTROY) {
            // The host's window goes, and ours with it.
            shell->clock.reset();
            shell->surface.reset();
            shell->forgetWindow();
        } else if (shell && shell->receive(message, lParam)) {
            return message == WM_ERASEBKGND || message == WM_SETCURSOR ? 1 : 0;
        }
        return DefWindowProcW(window, message, wParam, lParam);
    }
};

EditorShell::EditorShell(EditorClient& client, void* content, Size size, const EditorInfo&)
    : _native(std::make_unique<Native>(client, *static_cast<WindowContent*>(content), size)) {}

EditorShell::~EditorShell() = default;

bool EditorShell::attach(void* parent) { return _native->attach(static_cast<HWND>(parent)); }

void EditorShell::setSize(Size size) {
    _native->size = size;
    _native->resizeWindow();
}

void EditorShell::setScale(double scale) {
    _native->scale = scale;
    _native->resizeWindow();
}

void EditorShell::setVisible(bool visible) {
    _native->visible = visible;
    _native->showWindow();
}

void* EditorShell::view() const { return _native->window; }

void* EditorShell::settingsWindow() const { return nullptr; }
void EditorShell::showAbout() {}
void EditorShell::reloadSettings() {}
void EditorShell::refresh() {}
void EditorShell::setBrand(uint32_t, uint32_t) {}

void EditorShell::setAppearance(int appearance) {
    _native->appearance = appearance;
    _native->placeContent();
    _native->stale = true;
}

double EditorShell::toolbarInsetRight() const { return _native->toolbarInsetRight; }
void EditorShell::setToolbarInsetRight(double inset) { _native->toolbarInsetRight = inset; }

} // namespace kathos::ui
