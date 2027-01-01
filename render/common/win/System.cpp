//
//  System.cpp
//  kathos-render
//

#include "System.h"

#include <shellapi.h>

#include <cstdio>
#include <iterator>
#include <map>
#include <utility>

namespace kathos::ui {

HINSTANCE thisModule() {
    HMODULE module = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       reinterpret_cast<LPCWSTR>(&thisModule), &module);
    return module;
}

bool inApp() { return thisModule() == GetModuleHandleW(nullptr); }

std::string moduleTime() {
    wchar_t path[MAX_PATH * 4];
    const DWORD length = GetModuleFileNameW(thisModule(), path, static_cast<DWORD>(std::size(path)));
    WIN32_FILE_ATTRIBUTE_DATA file{};
    SYSTEMTIME utc{}, local{};
    if (length == 0 || length >= std::size(path) || !GetFileAttributesExW(path, GetFileExInfoStandard, &file) ||
        !FileTimeToSystemTime(&file.ftLastWriteTime, &utc) || !SystemTimeToTzSpecificLocalTime(nullptr, &utc, &local)) {
        return {};
    }
    char text[32];
    std::snprintf(text, sizeof text, "%04u-%02u-%02u %02u:%02u", unsigned{local.wYear}, unsigned{local.wMonth},
                  unsigned{local.wDay}, unsigned{local.wHour}, unsigned{local.wMinute});
    return text;
}

std::wstring wide(const std::string& utf8) {
    if (utf8.empty()) return {};
    const int length = static_cast<int>(utf8.size());
    std::wstring out(static_cast<size_t>(MultiByteToWideChar(CP_UTF8, 0, utf8.data(), length, nullptr, 0)), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, utf8.data(), length, out.data(), static_cast<int>(out.size()));
    return out;
}

std::string utf8(const std::wstring& wide) {
    if (wide.empty()) return {};
    const int length = static_cast<int>(wide.size());
    std::string out(static_cast<size_t>(WideCharToMultiByte(CP_UTF8, 0, wide.data(), length, nullptr, 0, nullptr, nullptr)), '\0');
    WideCharToMultiByte(CP_UTF8, 0, wide.data(), length, out.data(), static_cast<int>(out.size()), nullptr, nullptr);
    return out;
}

bool systemIsDark() {
    DWORD light = 1, size = sizeof light;
    RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
                 L"AppsUseLightTheme", RRF_RT_REG_DWORD, nullptr, &light, &size);
    return light == 0;
}

namespace {

std::map<UINT_PTR, std::function<void()>> waiting;

void CALLBACK runWaiting(HWND, UINT, UINT_PTR timer, DWORD) {
    KillTimer(nullptr, timer);
    const auto node = waiting.extract(timer);
    if (!node.empty()) node.mapped()();
}

} // namespace

void callLater(double seconds, std::function<void()> work) {
    const UINT_PTR timer = SetTimer(nullptr, 0, static_cast<UINT>(seconds * 1000.0), &runWaiting);
    if (timer) waiting[timer] = std::move(work);
}

void openInSystem(const std::wstring& target) {
    ShellExecuteW(nullptr, L"open", target.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
}

} // namespace kathos::ui
