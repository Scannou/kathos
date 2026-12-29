//
//  PageWindow.h
//  kathos-render
//
//  A window of its own with a Page in it, floating over the host's: the
//  settings, or a dialog.
//

#pragma once

#include "System.h"
#include "WindowSurface.h"

#include "kathos/render/Page.h"

#include <functional>
#include <memory>
#include <string>

namespace kathos::ui {

class PageWindow final : public PageHost {
public:
    struct Options {
        std::string title;
        bool resizable = false;
        Size smallest;
        // Beside the owner's window, else over it.
        bool beside = false;
    };

    explicit PageWindow(Options options) : _options(std::move(options)) {}
    ~PageWindow();
    PageWindow(const PageWindow&) = delete;
    PageWindow& operator=(const PageWindow&) = delete;

    // Show `page`, `size` points large (less if the screen is smaller), over the
    // window `owner` is in; or bring it to the front. The first time the window
    // gets its place, then it opens where it was.
    void open(Page& page, HWND owner, Size size);
    bool isOpen() const { return _window != nullptr; }
    HWND window() const { return _window; }
    // Show `page` in place of the one there, the window as high as it needs at the
    // width it has (`fittingHeight`), its top staying where it is.
    void showPage(Page& page, const std::function<double(double width)>& fittingHeight);
    // The page is going: the window too.
    void dropPage();
    // The widest it can be at first, for a page whose height depends on it.
    static double widthOnScreen(HWND owner, double wanted);

    void setDark(bool dark);
    // The window went, whoever closed it. May destroy this.
    std::function<void()> onClosed;

    // --- PageHost ---
    void redraw() override;
    void showMenu(const Menu& menu, const Rect& box) override;
    void editText(const Rect& box, const std::string& text, bool number,
                  std::function<void(const std::string& text, Edit edit)> edited) override;
    void pickColour(uint32_t argb, std::function<void(uint32_t)> picked) override;
    void openLink(const std::string& url) override { openInSystem(wide(url)); }
    void close() override;

private:
    friend class WindowClass<PageWindow>;
    static constexpr const wchar_t* kClassName = L"KathosPage";
    static constexpr UINT kClassStyle = CS_DBLCLKS;
    static LRESULT CALLBACK procedure(HWND window, UINT message, WPARAM wParam, LPARAM lParam);
    static LRESULT CALLBACK fieldProcedure(HWND field, UINT message, WPARAM wParam, LPARAM lParam);

    // Returns whether the message is dealt with, with `result`.
    bool receive(UINT message, WPARAM wParam, LPARAM lParam, LRESULT& result);
    void showDark();
    void destroyWindow();
    void closed();

    DWORD style() const;
    int pixels(double points) const;
    Point pointAt(LPARAM position) const;
    RECT onScreen(const Rect& box) const;
    RECT frameFor(Size size, const RECT& workArea) const;
    void place(RECT& frame, const RECT& owner, const RECT& workArea) const;
    void resized();
    void paint();
    void draw();
    void move(Point at);

    // The field typed in.
    struct Field {
        HWND window = nullptr;
        WNDPROC procedure = nullptr;   // the system's own
        HFONT font = nullptr;
        HBRUSH background = nullptr;
        bool number = false;
        std::function<void(const std::string&, Edit)> edited;
    };
    void endEdit(bool keep, Edit edit);

    const Options _options;
    WindowClass<PageWindow> _class;
    HWND _window = nullptr;
    std::unique_ptr<WindowSurface> _surface;
    Page* _page = nullptr;
    double _scale = 1.0;
    bool _dark = true;
    bool _hovering = false, _dragging = false;
    bool _paintLater = false;   // once the picture before is shown
    RECT _last{};   // where the window was; empty before it was open
    Field _field;
    // Gone with this: for what comes after a menu or a dialog of the system.
    std::shared_ptr<int> _alive = std::make_shared<int>(0);
};

} // namespace kathos::ui
