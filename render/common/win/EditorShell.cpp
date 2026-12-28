//
//  EditorShell.cpp
//  kathos-render
//
//  EditorShell on Windows: one child window in the host's, drawn once per
//  refresh of the screen when something changed, with the toolbar and the
//  resize grip over the picture. The settings and the dialogs are pages
//  (Page.h) in windows of their own.
//

#include "kathos/render/EditorShell.h"

#include "FrameClock.h"
#include "PageWindow.h"
#include "PopupMenu.h"
#include "System.h"
#include "WindowContent.h"

#include "kathos/render/DialogPage.h"
#include "kathos/render/PresetMenu.h"
#include "kathos/render/SettingsPage.h"
#include "kathos/render/Toolbar.h"

#include <kathos/core/Appearance.h>
#include <kathos/core/DenormalGuard.h>

#include <windowsx.h>

#include <cmath>
#include <optional>
#include <string>
#include <utility>

namespace kathos::ui {

namespace {

constexpr UINT kFrameMessage = WM_APP + 1;
constexpr double kGripSize = 16.0;
constexpr double kAppearanceCheckSeconds = 1.0;

double seconds() {
    LARGE_INTEGER count, frequency;
    QueryPerformanceCounter(&count);
    QueryPerformanceFrequency(&frequency);
    return static_cast<double>(count.QuadPart) / static_cast<double>(frequency.QuadPart);
}

constexpr Size kSettingsSize{1000.0, 760.0}, kSmallestSettings{360.0, 280.0};
constexpr const char* kSupportUrl = "https://ko-fi.com/scannou";

struct SettingsWindow {
    PageWindow window;
    SettingsPage page;

    explicit SettingsWindow(const EditorInfo& info)
        : window({"Kathos " + info.title + " Settings", true, kSmallestSettings, true}), page(window, info.title, info.version) {}
};

struct DialogWindow {
    PageWindow window{{"Kathos", false, {}, false}};
    DialogPage page;

    DialogWindow(const Dialog& dialog, Colour brand, std::function<void(size_t, const std::string&)> answered)
        : page(window, dialog, brand, std::move(answered)) {}
};

} // namespace

struct EditorShell::Native {
    EditorClient& client;
    WindowContent& content;
    const EditorInfo info;

    static constexpr const wchar_t* kClassName = L"KathosEditor";
    static constexpr UINT kClassStyle = 0;
    WindowClass<Native> windowClass;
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

    Toolbar toolbar;
    double toolbarInsetRight = Toolbar::kInset;
    bool mouseInside = false, frozenShown = false;
    std::optional<Toolbar::Button> overButton, pressedButton;
    bool contentPressed = false;   // the content follows the mouse until the button is up

    uint32_t brandLight = 0xFF1B8A3A, brandDark = 0xFF4CFF7C;
    std::unique_ptr<SettingsWindow> settings;   // from the first time they open
    std::unique_ptr<DialogWindow> dialog;       // while one is open
    // Gone with this: for what is chosen in a menu that outlives the editor.
    std::shared_ptr<int> alive = std::make_shared<int>(0);
    bool inMenu = false;

    Native(EditorClient& c, WindowContent& shown, Size s, const EditorInfo& i)
        : client(c), content(shown), info(i), size(s) {}
    ~Native() {
        if (inMenu) EndMenu();
        alive.reset();
        dialog.reset();
        settings.reset();
        closeWindow();
    }

    int pixels(double points) const { return static_cast<int>(std::lround(points * scale)); }

    // --- The window ---

    bool attach(HWND parent) {
        if (!parent) return false;
        // The host moves the editor to another window of its own.
        if (window) closeWindow();
        CreateWindowExW(0, WindowClass<Native>::name().c_str(), L"", WS_CHILD | WS_CLIPSIBLINGS | WS_CLIPCHILDREN, 0, 0,
                        pixels(size.w), pixels(size.h), parent, nullptr, thisModule(), this);
        if (!window) return false;
        surface = std::make_unique<WindowSurface>(window, WindowSurface::Kind::Animated);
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
        mouseInside = overGrip = false;
        overButton.reset();
    }

    // Frames only come while the editor is shown. Hidden, its settings go too.
    void showWindow() {
        if (!visible && settings) settings->window.close();
        if (!window) return;
        ShowWindow(window, visible ? SW_SHOWNA : SW_HIDE);
        if (!visible) clock.reset();
        else if (!clock) clock = std::make_unique<FrameClock>(window, kFrameMessage);
    }

    void resizeWindow() {
        placeContent();
        if (!window) return;
        SetWindowPos(window, nullptr, 0, 0, pixels(size.w), pixels(size.h), SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
        // At once, or the window shows the old picture at the new size.
        draw();
    }

    // --- Appearance ---

    bool dark() const { return appearance == AppearanceAuto ? systemDark : appearance == AppearanceDark; }

    Colour brand() const { return Colour(dark() ? brandDark : brandLight); }

    void placeContent() {
        content.place({size, scale, dark()});
        toolbar.place(size, toolbarInsetRight);
        content.setToolbar(toolbarShown() ? toolbar.box() : Rect{});
        if (settings) settings->window.setDark(dark());
        if (dialog) dialog->window.setDark(dark());
        stale = true;
    }

    // Windows tells top-level windows of a change, which this is not.
    void followSystem(double now) {
        if (appearance != AppearanceAuto || now - systemDarkAt < kAppearanceCheckSeconds) return;
        systemDarkAt = now;
        const bool wasDark = systemDark;
        systemDark = systemIsDark();
        if (systemDark != wasDark) placeContent();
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
        {
            Canvas canvas(&surface->canvas());
            drawGrip(canvas);
            if (toolbarShown()) toolbar.draw(canvas, PageColours(dark(), brand()), client.isFrozen(), overButton);
        }
        stale = !surface->show(surface->canvas().end());
    }

    // Three diagonal ridges, as on a window's size box.
    void drawGrip(Canvas& canvas) const {
        const Colour colour(dark() ? 0xFFFFFFFFu : 0xFF000000u, overGrip || drag ? 0.7 : 0.35);
        for (const double d : {4.0, 8.0, 12.0}) {
            canvas.moveTo({size.w - d, size.h - 2.0});
            canvas.lineTo({size.w - 2.0, size.h - d});
        }
        Stroke stroke{colour};
        stroke.width = 1.0;
        canvas.stroke(stroke);
    }

    // --- Toolbar ---

    bool toolbarShown() const { return mouseInside || client.isFrozen(); }

    // Whether it shows may have changed, and what.
    void updateToolbar() {
        frozenShown = client.isFrozen();
        content.setToolbar(toolbarShown() ? toolbar.box() : Rect{});
        stale = true;
    }

    void act(Toolbar::Button button) {
        if (button == Toolbar::Button::Settings) {
            showSettings();
            return;
        }
        client.toggleFreeze();
        updateToolbar();
    }

    // --- Mouse ---

    Point pointAt(LPARAM position) const { return {GET_X_LPARAM(position) / scale, GET_Y_LPARAM(position) / scale}; }
    bool onGrip(Point p) const { return p.x >= size.w - kGripSize && p.y >= size.h - kGripSize; }

    void press(Point at) {
        pressedButton = toolbar.at(at);
        if (pressedButton) {
            SetCapture(window);
            return;
        }
        if (!onGrip(at)) {
            contentPressed = content.press(at);
            if (contentPressed) SetCapture(window);
            return;
        }
        Drag begun{{}, size};
        GetCursorPos(&begun.from);
        drag = begun;
        SetCapture(window);
    }

    void release(Point at) {
        const auto pressed = std::exchange(pressedButton, std::nullopt);
        if (drag || pressed || contentPressed) ReleaseCapture();
        if (pressed && toolbar.at(at) == pressed) act(*pressed);
    }

    void move(Point at) {
        if (contentPressed) {
            content.drag(at);
            return;
        }
        if (!drag) {
            hover(at);
            return;
        }
        // On the screen, as the window changes under the mouse.
        POINT now{};
        GetCursorPos(&now);
        const Size wanted{std::round(drag->size.w + (now.x - drag->from.x) / scale),
                          std::round(drag->size.h + (now.y - drag->from.y) / scale)};
        client.requestResize(wanted);
    }

    void hover(Point at) {
        if (!mouseInside) {
            // To be told when the mouse leaves the window.
            TRACKMOUSEEVENT track{sizeof track, TME_LEAVE, window, 0};
            mouseInside = TrackMouseEvent(&track);
            updateToolbar();
        }
        const auto button = toolbar.at(at);
        const bool grip = !button && onGrip(at);
        content.hover(button ? std::nullopt : std::optional<Point>(at));
        if (grip == overGrip && button == overButton) return;
        overGrip = grip;
        overButton = button;
        stale = true;
    }

    void mouseGone() {
        mouseInside = overGrip = false;
        overButton.reset();
        content.hover(std::nullopt);
        updateToolbar();
    }

    // --- Menu, settings, dialogs ---

    void showMenu() {
        Menu menu;
        menu.push_back({"About Kathos " + info.title + "…", [this] { showAbout(window); }});
        menu.push_back(menuLine());
        menu.push_back({"Freeze", [this] { act(Toolbar::Button::Freeze); }, client.isFrozen()});
        menu.push_back(submenu("Presets", presetMenu(client.presetSource(), dialogsOver(window))));
        menu.push_back(menuLine());
        menu.push_back({"Settings…", [this] { showSettings(); }});
        for (MenuItem& item : client.menuItems()) menu.push_back(std::move(item));

        POINT at{};
        GetCursorPos(&at);
        const std::weak_ptr<int> still = alive;
        inMenu = true;
        const std::function<void()> run = chooseFrom(menu, window, at);
        if (still.expired()) return;
        inMenu = false;
        if (run) run();
    }

    void showSettings() {
        if (!window) return;
        if (!settings) {
            settings = std::make_unique<SettingsWindow>(info);
            settings->page.onChange = [this] { client.formEdited(); };
            settings->page.onAbout = [this] { showAbout(settings->window.window()); };
            settings->page.presetMenu = [this] { return presetMenu(client.presetSource(), dialogsOver(settings->window.window())); };
            settings->page.setBrand(brandLight, brandDark);
            settings->window.setDark(dark());
        }
        // Built afresh each time.
        settings->page.setForm(client.buildForm());
        const double width = PageWindow::widthOnScreen(window, kSettingsSize.w);
        settings->window.open(settings->page, window, {width, settings->page.fittingHeight(width)});
    }

    void show(const Dialog& shown, HWND over, std::function<void(size_t, const std::string&)> answered) {
        if (!window) return;
        dialog = std::make_unique<DialogWindow>(shown, brand(), std::move(answered));
        dialog->window.setDark(dark());
        dialog->window.onClosed = [this] { dialog.reset(); };
        dialog->window.open(dialog->page, over && IsWindow(over) ? over : window, DialogPage::fittingSize(shown));
    }

    void showAbout(HWND over) {
        const std::string built = moduleTime();
        Dialog about;
        about.title = "Kathos " + info.title;
        about.text = "Version " + info.version + (built.empty() ? "" : ", built " + built) + "\n" + info.description +
                     "\n\nCopyright © 2026 Scannou. MIT License.";
        about.buttons = {"OK", "Support on Ko-fi"};
        about.mark = true;
        about.link = info.url;
        show(about, over, [](size_t button, const std::string&) {
            if (button == 1) openInSystem(wide(kSupportUrl));
        });
    }

    // The Presets menu's dialogs, over the editor or its settings.
    struct Dialogs final : PresetDialogs {
        Native* shell;
        std::weak_ptr<int> alive;
        HWND over;

        Dialogs(Native& s, HWND o) : shell(&s), alive(s.alive), over(o) {}

        void ask(const Dialog& dialog, std::function<void(size_t, const std::string&)> answered) {
            if (!alive.expired()) shell->show(dialog, over, std::move(answered));
        }
        void askName(std::function<void(const std::string&)> save) override {
            Dialog d{"Save Preset", "Saves the current settings under this name.", {"Save", "Cancel"}, 1};
            d.field = true;
            ask(d, [save](size_t button, const std::string& typed) {
                if (button == 0) save(typed);
            });
        }
        void confirm(const std::string& message, const std::string& text, const std::string& action,
                     std::function<void()> yes) override {
            ask({message, text, {action, "Cancel"}, 1}, [yes](size_t button, const std::string&) {
                if (button == 0) yes();
            });
        }
        void tellFailure(const std::string& message) override { ask({message, "", {"OK"}}, nullptr); }
        std::string fileManager() const override { return "Explorer"; }
        void showFolder(const std::filesystem::path& folder) override { openInSystem(folder.wstring()); }
    };

    std::shared_ptr<PresetDialogs> dialogsOver(HWND over) { return std::make_shared<Dialogs>(*this, over); }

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
            case WM_LBUTTONUP: release(pointAt(lParam)); return true;
            case WM_CAPTURECHANGED:
                drag.reset();
                pressedButton.reset();
                if (std::exchange(contentPressed, false)) content.release();
                stale = true;
                return true;
            case WM_RBUTTONUP: showMenu(); return true;
            case WM_MOUSELEAVE: mouseGone(); return true;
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

EditorShell::EditorShell(EditorClient& client, void* content, Size size, const EditorInfo& info)
    : _native(std::make_unique<Native>(client, *static_cast<WindowContent*>(content), size, info)) {}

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

// Only the standalone apps and Kathos Suite add pages of their own.
void* EditorShell::settingsWindow() const { return nullptr; }

void EditorShell::showAbout() { _native->showAbout(_native->window); }

void EditorShell::reloadSettings() {
    if (_native->settings && _native->settings->window.isOpen()) _native->settings->page.reload();
}

void EditorShell::refresh() {
    if (_native->client.isFrozen() != _native->frozenShown) _native->updateToolbar();
}

void EditorShell::setBrand(uint32_t light, uint32_t dark) {
    _native->brandLight = light;
    _native->brandDark = dark;
    if (_native->settings) _native->settings->page.setBrand(light, dark);
}

void EditorShell::setAppearance(int appearance) {
    _native->appearance = appearance;
    _native->placeContent();
}

double EditorShell::toolbarInsetRight() const { return _native->toolbarInsetRight; }
void EditorShell::setToolbarInsetRight(double inset) {
    _native->toolbarInsetRight = inset;
    _native->placeContent();
}

} // namespace kathos::ui
