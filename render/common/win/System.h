//
//  System.h
//  kathos-render
//
//  Small pieces of Windows the editor's windows share.
//

#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <functional>
#include <string>

namespace kathos::ui {

// The module this code is in: the plugin, not the host.
HINSTANCE thisModule();
// That is the program itself: a standalone app, which has the plugin built in.
bool inApp();
// When its file was written, as "2026-12-27 18:47" local time; empty if that
// cannot be read.
std::string moduleTime();

std::wstring wide(const std::string& utf8);
std::string utf8(const std::wstring& wide);

// Apps are to be dark, as the user set it for all of Windows.
bool systemIsDark();
// Run `work` on this thread after so many seconds, while it looks at its
// messages.
void callLater(double seconds, std::function<void()> work);
// Open a web address in the browser, or a folder in Explorer.
void openInSystem(const std::wstring& target);

// A window class while there are windows of it. Its name is this module's own: a
// host loads several Kathos plugins, each with its own window procedure. It goes
// with the last window, as the module may be unloaded after that.
template <class Window>
class WindowClass {
public:
    WindowClass() {
        if (_users++ > 0) return;
        WNDCLASSEXW c{};
        c.cbSize = sizeof c;
        c.style = Window::kClassStyle;
        c.lpfnWndProc = &Window::procedure;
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
        return Window::kClassName + std::to_wstring(reinterpret_cast<uintptr_t>(thisModule()));
    }

private:
    static inline int _users = 0;
};

} // namespace kathos::ui
