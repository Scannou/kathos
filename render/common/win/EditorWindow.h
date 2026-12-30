//
//  EditorWindow.h
//  kathos-render
//
//  An analyzer's editor on Windows: one child window in the host's or in Kathos
//  Suite's, drawn once per refresh of the screen when something changed, with
//  the toolbar and the resize grip over the picture. The settings and the
//  dialogs are pages (Page.h) in windows of their own.
//

#pragma once

#include "Dialogs.h"
#include "EditorPane.h"
#include "FrameClock.h"
#include "SettingsTabs.h"
#include "System.h"
#include "WindowContent.h"

#include "kathos/render/EditorShell.h"
#include "kathos/render/Toolbar.h"

#include <kathos/core/Appearance.h>

#include <cstdint>
#include <memory>
#include <optional>

namespace kathos::ui {

// The resize grip in a bottom right corner: its size, and its picture in an
// editor of `size`.
inline constexpr double kGripSize = 16.0;
void drawGrip(Canvas& canvas, Size size, bool dark, bool active);

class EditorWindow {
public:
    EditorWindow(EditorClient& client, WindowContent& content, Size size, const EditorInfo& info);
    ~EditorWindow();
    EditorWindow(const EditorWindow&) = delete;
    EditorWindow& operator=(const EditorWindow&) = delete;

    bool attach(HWND parent);
    HWND window() const { return _window; }
    WindowContent& content() { return _content; }

    void setSize(Size size);
    void setScale(double scale);
    // In a pane: its place in the suite's window, in pixels, and its size.
    void setPlace(POINT corner, Size size);
    void setVisible(bool visible);

    // Make it a panel of Kathos Suite.
    void setPane(EditorPane pane);
    // It may be hidden (not the last panel); it lies in the suite's bottom right
    // corner, where the suite's grip is.
    void setPaneState(bool canHide, bool inCorner);

    SettingsTabs& settings();
    void showAbout(HWND over);
    void reloadSettings();
    void refresh();
    void setBrand(uint32_t light, uint32_t dark);
    void setAppearance(int appearance);
    double toolbarInsetRight() const { return _toolbarInsetRight; }
    void setToolbarInsetRight(double inset);

    // A frame of the time `now`, drawn and then shown. A panel's come from Kathos
    // Suite, which draws all panels before it shows them; else from its own clock.
    void frame(double now);
    void showFrame();

private:
    friend class WindowClass<EditorWindow>;
    static constexpr const wchar_t* kClassName = L"KathosEditor";
    static constexpr UINT kClassStyle = 0;
    static LRESULT CALLBACK procedure(HWND window, UINT message, WPARAM wParam, LPARAM lParam);
    bool receive(UINT message, LPARAM lParam);   // whether the message is dealt with

    int pixels(double points) const;
    Point pointAt(LPARAM position) const;
    POINT onScreen(Point p) const;
    void closeWindow();
    void forgetWindow();
    void showWindow();
    void resizeWindow();

    bool dark() const;
    Colour brand() const;
    void placeContent();
    void followSystem(double now);

    void draw();

    bool toolbarShown() const;
    void updateToolbar();
    void act(Toolbar::Button button);

    bool onGrip(Point p) const;
    void press(Point at);
    void release(Point at);
    void move(Point at);
    void hover(Point at);
    void mouseGone();

    void makeSettingsPage();
    void showSettings();
    void showMenu();

    EditorClient& _client;
    WindowContent& _content;
    const EditorInfo _info;

    WindowClass<EditorWindow> _class;
    HWND _window = nullptr;
    std::unique_ptr<WindowSurface> _surface;   // these two while there is a window
    std::unique_ptr<FrameClock> _clock;
    POINT _corner{};       // in the parent, pixels
    Size _size;            // points
    double _scale = 1.0;   // pixels per point
    bool _visible = true;
    bool _stale = true;    // the window has to be drawn whatever the content says

    int _appearance = AppearanceAuto;
    bool _systemDark = systemIsDark();
    double _systemDarkAt = 0.0;
    uint32_t _brandLight = 0xFF1B8A3A, _brandDark = 0xFF4CFF7C;

    // The grip, while it is dragged.
    struct Drag {
        POINT from;
        Size size;
    };
    std::optional<Drag> _drag;
    bool _overGrip = false;

    Toolbar _toolbar;
    double _toolbarInsetRight = Toolbar::kInset;
    bool _mouseInside = false, _frozenShown = false;
    std::optional<Toolbar::Button> _overButton, _pressedButton;
    bool _contentPressed = false;   // the content follows the mouse until the button is up
    bool _overDragged = false;      // the mouse is over something in the content that moves left and right

    std::optional<EditorPane> _pane;
    bool _inCorner = false;
    LPCWSTR _paneCursor = nullptr;   // over a divider or the suite's grip

    std::unique_ptr<SettingsTabs> _ownSettings;     // from the first time they open, on its own
    std::unique_ptr<SettingsPage> _settingsPage;
    Dialogs _dialogs;
    // Gone with this: for what is chosen in a menu that outlives the editor.
    std::shared_ptr<int> _alive = std::make_shared<int>(0);
    bool _inMenu = false;
};

} // namespace kathos::ui
