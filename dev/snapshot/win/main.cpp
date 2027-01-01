//
//  main.cpp
//  kathos-snapshot (Windows)
//
//  Loads a .clap, opens its editor in a window and plays a chord into it, as a
//  host does, and saves pictures of the window: as it opens, resized by the
//  host, at one and a half times the scale, and opened again. Then it uses the
//  editor as one does with mouse and keyboard, and saves pictures of its menu,
//  settings and dialogs. Fails when a size, a picture or what came of a click is
//  not what it should be. The user's presets are left alone: they go to
//  <folder>/AppData. Then every slider of the settings is dragged to and fro while
//  loud and restless music plays. If the plugin crashes or hangs it prints where.
//
//  kathos-snapshot <plugin.clap> <folder>
//
//  Or it measures how many frames a second the editor shows, and how long each
//  takes:
//
//  kathos-snapshot frames <plugin.clap>
//
//  Or, for Kathos Suite, the same for each of its presets, and for one of them in
//  other themes and without each of its panels, which tells what is slow:
//
//  kathos-snapshot presets <Kathos Suite.clap>
//

#include "../../../plugins/suite/src/FactoryPresets.h"
#include "../../win/Png.h"

#include <clap/clap.h>
#include <kathos/core/StateCodec.h>
#include <kathos/suite/SuiteLayout.h>
#include <kathos/suite/SuiteTheme.h>

#include <dbghelp.h>
#include <dwmapi.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <map>
#include <random>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#ifndef PW_RENDERFULLCONTENT
#define PW_RENDERFULLCONTENT 0x00000002
#endif

namespace {

constexpr double kSampleRate = 48000.0;
constexpr uint32_t kBlock = 512;

void require(bool ok, const std::string& what) {
    if (!ok) throw std::runtime_error(what);
}

HWND g_window = nullptr;

// Counts on while messages are dealt with: watch() looks at it.
std::atomic<uint64_t> g_alive{0};

// How long the windows took over their frames, while that is measured.
constexpr UINT kFrameMessage = WM_APP + 1;   // EditorWindow's
bool g_measuring = false;
using Milliseconds = std::chrono::duration<double, std::milli>;
struct Frames {
    std::vector<double> took, apart;   // milliseconds
    std::chrono::steady_clock::time_point last{};
};
std::map<HWND, Frames> g_frames;

// Sees the windows' frames also while the system deals with the messages itself, as
// it does while a window is moved.
LRESULT CALLBACK seeFrames(int code, WPARAM removed, LPARAM message) {
    const auto& m = *reinterpret_cast<const MSG*>(message);
    if (code == HC_ACTION && removed == PM_REMOVE && g_measuring && m.message == kFrameMessage) {
        Frames& frames = g_frames[m.hwnd];
        const auto now = std::chrono::steady_clock::now();
        if (frames.last.time_since_epoch().count() != 0) frames.apart.push_back(Milliseconds(now - frames.last).count());
        frames.last = now;
    }
    return CallNextHookEx(nullptr, code, removed, message);
}

void resizeWindowTo(uint32_t width, uint32_t height) {
    RECT r{0, 0, static_cast<LONG>(width), static_cast<LONG>(height)};
    AdjustWindowRect(&r, WS_OVERLAPPEDWINDOW, FALSE);
    SetWindowPos(g_window, nullptr, 0, 0, r.right - r.left, r.bottom - r.top, SWP_NOMOVE | SWP_NOZORDER);
}

// Windows keeps windows no larger than the screen, which may be small here.
LRESULT CALLBACK hostProcedure(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    const LRESULT result = DefWindowProcW(window, message, wParam, lParam);
    if (message == WM_GETMINMAXINFO) reinterpret_cast<MINMAXINFO*>(lParam)->ptMaxTrackSize = {8000, 8000};
    return result;
}

const void* hostExtension(const clap_host*, const char* id) {
    static const clap_host_gui gui{
        [](const clap_host*) {},
        [](const clap_host*, uint32_t width, uint32_t height) {
            resizeWindowTo(width, height);
            return true;
        },
        [](const clap_host*) { return false; },
        [](const clap_host*) { return false; },
        [](const clap_host*, bool) {},
    };
    return std::strcmp(id, CLAP_EXT_GUI) == 0 ? &gui : nullptr;
}

void pump(double seconds) {
    const auto end = std::chrono::steady_clock::now() + std::chrono::duration<double>(seconds);
    while (std::chrono::steady_clock::now() < end) {
        ++g_alive;
        MSG m;
        while (std::chrono::steady_clock::now() < end && PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) {
            TranslateMessage(&m);
            const auto before = std::chrono::steady_clock::now();
            DispatchMessageW(&m);
            if (g_measuring && m.message == kFrameMessage) {
                g_frames[m.hwnd].took.push_back(Milliseconds(std::chrono::steady_clock::now() - before).count());
            }
        }
        MsgWaitForMultipleObjects(0, nullptr, FALSE, 5, QS_ALLINPUT);
    }
}

// While set, play() plays noise that jumps about in level and place, falls silent
// and goes over full scale.
std::atomic<bool> g_restless{false};

void makeRestless(std::vector<float>& left, std::vector<float>& right, std::mt19937& random) {
    static float level = 0.5f, side = 0.0f;
    static int blocks = 0;
    std::uniform_real_distribution<float> any(-1.0f, 1.0f);
    if (blocks-- <= 0) {
        blocks = 4 + static_cast<int>(random() % 20);
        level = random() % 5 == 0 ? 0.0f : std::pow(10.0f, 1.5f * any(random) - 1.0f);
        side = any(random);
    }
    for (size_t i = 0; i < left.size(); ++i) {
        const float same = any(random), other = any(random), mix = std::fabs(side);
        left[i] = level * same;
        right[i] = level * ((side < 0.0f ? -same : same) * (1.0f - mix) + other * mix);
    }
}

// The chord has a bass under it that slides from 80 to 45 Hz every 0.8 s.
std::atomic<bool> g_slidingBass{false};

// Am7, until told to stop.
void play(const clap_plugin* plugin, const std::atomic<bool>& stop) {
    const double notes[] = {220.0, 261.63, 329.63, 392.0};
    std::vector<float> left(kBlock), right(kBlock), outLeft(kBlock), outRight(kBlock);
    float* in[] = {left.data(), right.data()};
    float* out[] = {outLeft.data(), outRight.data()};
    const clap_input_events noEvents{nullptr, [](const clap_input_events*) -> uint32_t { return 0; },
                                     [](const clap_input_events*, uint32_t) -> const clap_event_header* { return nullptr; }};
    const clap_output_events ignored{nullptr, [](const clap_output_events*, const clap_event_header*) { return true; }};
    plugin->start_processing(plugin);
    uint64_t frame = 0;
    std::mt19937 random;   // the same noise every time
    auto next = std::chrono::steady_clock::now();
    while (!stop.load()) {
        for (uint32_t i = 0; i < kBlock; ++i, ++frame) {
            // Each note from a place of its own, from left to right.
            double l = 0.0, r = 0.0, pan = 0.1;
            for (const double hz : notes) {
                const double v = 0.12 * std::sin(6.283185307179586 * hz * static_cast<double>(frame) / kSampleRate);
                l += v * (1.0 - pan);
                r += v * pan;
                pan += 0.27;
            }
            if (g_slidingBass.load()) {
                const double t = std::fmod(static_cast<double>(frame) / kSampleRate, 0.8), k = std::log(45.0 / 80.0) / 0.8;
                const double bass = 0.25 * std::sin(6.283185307179586 * 80.0 * (std::exp(k * t) - 1.0) / k);
                l += bass;
                r += bass;
            }
            left[i] = static_cast<float>(l);
            right[i] = static_cast<float>(r);
        }
        if (g_restless.load()) makeRestless(left, right, random);
        clap_audio_buffer input{in, nullptr, 2, 0, 0}, output{out, nullptr, 2, 0, 0};
        clap_process process{};
        process.frames_count = kBlock;
        process.audio_inputs = &input;
        process.audio_outputs = &output;
        process.audio_inputs_count = process.audio_outputs_count = 1;
        process.in_events = &noEvents;
        process.out_events = &ignored;
        // A song at 120 in 4/4, from bar 9 on, for bar and beat lines.
        const double beat = 32.0 + static_cast<double>(frame - kBlock) / kSampleRate * 2.0;
        clap_event_transport song{};
        song.header = {sizeof song, 0, CLAP_CORE_EVENT_SPACE_ID, CLAP_EVENT_TRANSPORT, 0};
        song.flags = CLAP_TRANSPORT_IS_PLAYING | CLAP_TRANSPORT_HAS_TEMPO | CLAP_TRANSPORT_HAS_BEATS_TIMELINE | CLAP_TRANSPORT_HAS_TIME_SIGNATURE;
        song.tempo = 120.0;
        song.tsig_num = song.tsig_denom = 4;
        song.song_pos_beats = static_cast<clap_beattime>(beat * static_cast<double>(CLAP_BEATTIME_FACTOR));
        song.bar_start = static_cast<clap_beattime>(std::floor(beat / 4.0) * 4.0 * static_cast<double>(CLAP_BEATTIME_FACTOR));
        song.bar_number = static_cast<int32_t>(beat / 4.0);
        process.transport = &song;
        plugin->process(plugin, &process);
        next += std::chrono::duration_cast<std::chrono::steady_clock::duration>(std::chrono::duration<double>(kBlock / kSampleRate));
        std::this_thread::sleep_until(next);
    }
    plugin->stop_processing(plugin);
}

// A window's contents as the screen has them. Throws when they are blank.
void saveWindow(HWND window, const std::filesystem::path& path) {
    RECT area{};
    GetClientRect(window, &area);
    const auto width = static_cast<uint32_t>(area.right), height = static_cast<uint32_t>(area.bottom);
    require(width > 0 && height > 0, path.filename().string() + ": there is no window");
    BITMAPINFO info{};
    info.bmiHeader = {sizeof info.bmiHeader, area.right, -area.bottom, 1, 32, BI_RGB, 0, 0, 0, 0, 0};
    void* bits = nullptr;
    const HDC screen = GetDC(nullptr);
    const HDC memory = CreateCompatibleDC(screen);
    const HBITMAP bitmap = CreateDIBSection(memory, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
    const HGDIOBJ old = SelectObject(memory, bitmap);
    const BOOL printed = PrintWindow(window, memory, PW_CLIENTONLY | PW_RENDERFULLCONTENT);
    GdiFlush();
    auto* pixels = static_cast<uint32_t*>(bits);
    std::set<uint32_t> colours;
    for (size_t i = 0; i < size_t{width} * height; ++i) {
        pixels[i] |= 0xFF000000u;
        colours.insert(pixels[i]);
    }
    std::printf("%s: %u x %u, %zu colours\n", path.filename().string().c_str(), width, height, colours.size());
    pictures::savePng({width, height, width * 4, static_cast<const BYTE*>(bits)}, path);
    SelectObject(memory, old);
    DeleteObject(bitmap);
    DeleteDC(memory);
    ReleaseDC(nullptr, screen);
    require(printed && colours.size() > 20, path.filename().string() + ": there is no picture");
}

void save(uint32_t width, uint32_t height, const std::filesystem::path& path) {
    RECT area{};
    GetClientRect(g_window, &area);
    require(area.right == static_cast<LONG>(width) && area.bottom == static_cast<LONG>(height),
            path.filename().string() + ": the window is " + std::to_string(area.right) + " x " + std::to_string(area.bottom));
    saveWindow(g_window, path);
}

// --- Mouse and keyboard ---

HWND editorWindow() { return GetWindow(g_window, GW_CHILD); }

// The plugin's window over the host's: its settings or a dialog.
HWND pageWindow() {
    HWND found = nullptr;
    EnumThreadWindows(GetCurrentThreadId(), [](HWND w, LPARAM out) -> BOOL {
        wchar_t name[64] = {};
        GetClassNameW(w, name, 64);
        if (!IsWindowVisible(w) || std::wstring(name).rfind(L"KathosPage", 0) != 0) return TRUE;
        *reinterpret_cast<HWND*>(out) = w;   // the topmost comes first
        return FALSE;
    }, reinterpret_cast<LPARAM>(&found));
    return found;
}

void click(HWND window, int x, int y) {
    const LPARAM at = MAKELPARAM(x, y);
    SendMessageW(window, WM_MOUSEMOVE, 0, at);
    SendMessageW(window, WM_LBUTTONDOWN, MK_LBUTTON, at);
    SendMessageW(window, WM_LBUTTONUP, 0, at);
    pump(0.4);
}

// Right-click the editor, take a picture of the menu if there is a path for it,
// and press `keys`: a letter goes to the only item it begins, kUp and kDown move
// (round the ends too), kEnter chooses.
constexpr char kUp = '\1', kDown = '\2', kEnter = '\r';
void useMenu(const std::string& keys, const std::filesystem::path& picture = {}) {
    std::string failure;
    std::thread user([&] {
        std::this_thread::sleep_for(std::chrono::milliseconds(700));
        const HWND menu = FindWindowW(L"#32768", nullptr);
        if (!menu) failure = "no menu";
        try {
            CoInitializeEx(nullptr, COINIT_MULTITHREADED);
            if (menu && !picture.empty()) saveWindow(menu, picture);
        } catch (const std::exception& e) {
            failure = e.what();
        }
        for (const char key : keys) {
            const WPARAM named = key == kEnter ? VK_RETURN : key == kUp ? VK_UP : key == kDown ? VK_DOWN : 0;
            if (named) PostMessageW(editorWindow(), WM_KEYDOWN, named, 0);
            else PostMessageW(editorWindow(), WM_CHAR, static_cast<WPARAM>(key), 0);
            std::this_thread::sleep_for(std::chrono::milliseconds(300));
        }
        // Whatever is still open goes.
        for (int i = 0; i < 3; ++i) {
            if (FindWindowW(L"#32768", nullptr)) PostMessageW(editorWindow(), WM_KEYDOWN, VK_ESCAPE, 0);
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }
    });
    SendMessageW(editorWindow(), WM_RBUTTONUP, 0, MAKELPARAM(150, 150));
    user.join();
    require(failure.empty(), "menu: " + failure);
    pump(0.6);
}

void type(const std::wstring& text) {
    const HWND field = GetFocus();
    wchar_t name[16] = {};
    GetClassNameW(field, name, 16);
    require(std::wstring(name) == L"Edit", "nothing to type in");
    for (const wchar_t c : text) SendMessageW(field, WM_CHAR, c, 0);
    pump(0.3);
}

std::string stateOf(const clap_plugin* plugin) {
    std::string out;
    const auto* state = static_cast<const clap_plugin_state*>(plugin->get_extension(plugin, CLAP_EXT_STATE));
    const clap_ostream stream{&out, [](const clap_ostream* s, const void* data, uint64_t size) -> int64_t {
        static_cast<std::string*>(s->ctx)->append(static_cast<const char*>(data), static_cast<size_t>(size));
        return static_cast<int64_t>(size);
    }};
    require(state && state->save(plugin, &stream), "no state");
    return out;
}

void loadState(const clap_plugin* plugin, const std::string& text) {
    std::string bytes = "P31S";
    for (const uint32_t v : {uint32_t{2}, static_cast<uint32_t>(text.size())}) {
        for (int i = 0; i < 4; ++i) bytes += static_cast<char>(v >> (8 * i));
    }
    bytes += text;
    struct Input {
        const std::string& bytes;
        size_t at;
    } input{bytes, 0};
    const clap_istream stream{&input, [](const clap_istream* s, void* data, uint64_t size) -> int64_t {
        auto& in = *static_cast<Input*>(s->ctx);
        const size_t n = std::min(static_cast<size_t>(size), in.bytes.size() - in.at);
        std::memcpy(data, in.bytes.data() + in.at, n);
        in.at += n;
        return static_cast<int64_t>(n);
    }};
    const auto* state = static_cast<const clap_plugin_state*>(plugin->get_extension(plugin, CLAP_EXT_STATE));
    require(state && state->load(plugin, &stream), "the state does not load");
}

// A window in the host's or in Kathos Suite's, by its title.
HWND panelWindow(const std::wstring& title) {
    struct Search {
        const std::wstring& title;
        HWND found;
    } search{title, nullptr};
    EnumChildWindows(g_window, [](HWND w, LPARAM out) -> BOOL {
        auto& s = *reinterpret_cast<Search*>(out);
        wchar_t name[64] = {}, text[64] = {};
        GetClassNameW(w, name, 64);
        GetWindowTextW(w, text, 64);
        if (std::wstring(name).rfind(L"KathosEditor", 0) == 0 && text == s.title) s.found = w;
        return s.found ? FALSE : TRUE;
    }, reinterpret_cast<LPARAM>(&search));
    return search.found;
}

SIZE sizeOf(HWND window) {
    RECT r{};
    GetClientRect(window, &r);
    return {r.right, r.bottom};
}

// Drag every slider of the open settings from end to end and back. They are found
// by trying: pressed and moved, a slider changes the plugin's state.
void dragSliders(const clap_plugin* plugin) {
    const HWND page = pageWindow();
    require(page != nullptr, "no settings to drag sliders in");
    // Popups open their menu when pressed; this closes it.
    std::atomic<bool> done{false};
    std::thread closer([&] {
        while (!done.load()) {
            if (FindWindowW(L"#32768", nullptr)) {
                PostMessageW(page, WM_KEYDOWN, VK_ESCAPE, 0);
                for (int i = 0; i < 100 && FindWindowW(L"#32768", nullptr); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(10));
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
    });
    g_restless.store(true);
    const SIZE size = sizeOf(page);
    const auto at = [](int x, int y) { return MAKELPARAM(x, y); };
    using Clock = std::chrono::steady_clock;
    const auto since = [](Clock::time_point t) { return std::chrono::duration<double>(Clock::now() - t).count(); };
    const Clock::time_point began = Clock::now();
    int found = 0, menus = 0;
    double inMenus = 0.0;
    for (int part = 0; part < 3; ++part) {
        std::vector<POINT> used;   // sliders and popups
        for (int x = 60; x < size.cx - 40; x += 90) {
            for (int y = 84; y < size.cy - 4; y += 9) {
                // The same one, further on.
                if (std::any_of(used.begin(), used.end(), [&](POINT p) { return x - p.x < 300 && std::abs(y - p.y) < 25; })) continue;
                ++g_alive;
                const Clock::time_point pressed = Clock::now();
                SendMessageW(page, WM_LBUTTONDOWN, MK_LBUTTON, at(x, y));
                if (const double took = since(pressed); took > 0.03) {
                    ++menus;
                    inMenus += took;
                    used.push_back({x, y});
                }
                const std::string before = stateOf(plugin);
                SendMessageW(page, WM_MOUSEMOVE, MK_LBUTTON, at(x + 45, y));
                if (stateOf(plugin) != before) {
                    ++found;
                    used.push_back({x, y});
                    for (int i = 0; i <= 40; ++i) {
                        const int step = std::abs(20 - i) * 18;   // out to the right end, over the left one and back
                        SendMessageW(page, WM_MOUSEMOVE, MK_LBUTTON, at(x + 180 - step, y));
                        pump(0.016);
                    }
                    SendMessageW(page, WM_MOUSEMOVE, MK_LBUTTON, at(x, y));
                }
                // Let go elsewhere, so that nothing else is clicked.
                SendMessageW(page, WM_LBUTTONUP, 0, at(-1, -1));
            }
        }
        SendMessageW(page, WM_MOUSEWHEEL, MAKEWPARAM(0, static_cast<WORD>(-WHEEL_DELTA * 9)), 0);
        pump(0.1);
    }
    g_restless.store(false);
    done.store(true);
    closer.join();
    std::printf("sliders dragged: %d in %.0f seconds, %.0f of them in %d menus\n", found, since(began), inMenus, menus);
    std::fflush(stdout);
    require(found > 0, "no sliders in the settings");
}

// The frames each window of the editor shows in `seconds`.
void measureFrames(const std::string& name, double seconds = 5.0) {
    g_frames.clear();
    const HHOOK hook = SetWindowsHookExW(WH_GETMESSAGE, seeFrames, nullptr, GetCurrentThreadId());
    g_measuring = true;
    pump(seconds);
    g_measuring = false;
    UnhookWindowsHookEx(hook);
    DWM_TIMING_INFO timing{};
    timing.cbSize = sizeof timing;
    if (SUCCEEDED(DwmGetCompositionTimingInfo(nullptr, &timing)) && timing.rateRefresh.uiDenominator > 0) {
        std::printf("frames: the screen shows %.1f a second\n",
                    static_cast<double>(timing.rateRefresh.uiNumerator) / timing.rateRefresh.uiDenominator);
    }
    for (auto& [window, frames] : g_frames) {
        auto& [took, apart, last] = frames;
        if (apart.empty()) continue;
        if (took.empty()) took.push_back(0.0);
        std::sort(took.begin(), took.end());
        std::sort(apart.begin(), apart.end());
        wchar_t title[64] = {};
        GetWindowTextW(window, title, 64);
        std::printf("frames: %s %ls: %.1f a second, %.1f ms apart (5%%: %.1f, 95%%: %.1f, most: %.1f), drawn in %.1f ms (95%%: %.1f, most: %.1f)\n",
                    name.c_str(), title, static_cast<double>(apart.size() + 1) / seconds, apart[apart.size() / 2],
                    apart[apart.size() * 5 / 100], apart[apart.size() * 95 / 100], apart.back(), took[took.size() / 2],
                    took[took.size() * 95 / 100], took.back());
    }
    std::fflush(stdout);
}

// The frames while the settings are moved about by their title bar.
void measureWhileMoving(const std::string& name) {
    const HWND page = pageWindow();
    SetForegroundWindow(page);
    pump(0.3);
    RECT before{};
    GetWindowRect(page, &before);
    const POINT grab{before.left + 120, before.top + 14};
    POINT mouse{};
    GetCursorPos(&mouse);
    SetCursorPos(grab.x, grab.y);
    if (WindowFromPoint(grab) != page) {
        std::printf("frames: something is over the settings, which are not moved\n");
        return;
    }
    const auto button = [](DWORD flags) {
        INPUT input{};
        input.type = INPUT_MOUSE;
        input.mi.dwFlags = flags;
        SendInput(1, &input, sizeof input);
    };
    // As on every PC; a server shows only an outline until the window is let go.
    BOOL whole = TRUE;
    SystemParametersInfoW(SPI_GETDRAGFULLWINDOWS, 0, &whole, 0);
    if (!whole) SystemParametersInfoW(SPI_SETDRAGFULLWINDOWS, TRUE, nullptr, 0);
    LONG furthest = 0;
    std::thread user([&] {
        std::this_thread::sleep_for(std::chrono::milliseconds(300));
        button(MOUSEEVENTF_LEFTDOWN);
        const auto began = std::chrono::steady_clock::now();
        for (double t = 0.0; t < 3.0; t = std::chrono::duration<double>(std::chrono::steady_clock::now() - began).count()) {
            SetCursorPos(grab.x + static_cast<int>(120.0 * std::sin(4.0 * t)), grab.y + static_cast<int>(40.0 * std::sin(7.0 * t)));
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
            RECT now{};
            GetWindowRect(page, &now);
            furthest = std::max(furthest, std::abs(now.left - before.left));
        }
        button(MOUSEEVENTF_LEFTUP);
    });
    measureFrames(name + " (settings moving)", 3.3);
    user.join();
    pump(0.3);
    SetCursorPos(mouse.x, mouse.y);
    if (!whole) SystemParametersInfoW(SPI_SETDRAGFULLWINDOWS, FALSE, nullptr, 0);
    std::printf("frames: the settings moved by up to %ld\n", furthest);
}

bool frozen(const clap_plugin* plugin) { return stateOf(plugin).find("param.freeze=1") != std::string::npos; }

// The toolbar, the menu, the settings and the presets of an editor that is open.
void use(const clap_plugin* plugin, const std::filesystem::path& folder, const std::string& name) {
    constexpr int buttonY = 8 + 15, kApart = 36;

    useMenu("f", folder / (name + "-5-menu.png"));
    require(frozen(plugin), "Freeze in the menu does nothing");
    saveWindow(g_window, folder / (name + "-6-toolbar.png"));
    // The toolbar is left of whatever labels there are; Freeze is its first button.
    int freezeX = std::max<int>(0, sizeOf(editorWindow()).cx - 220);
    while (frozen(plugin) && freezeX < sizeOf(editorWindow()).cx) click(editorWindow(), freezeX += 10, buttonY);
    require(!frozen(plugin), "Freeze in the toolbar does nothing");

    click(editorWindow(), freezeX + kApart, buttonY);
    require(pageWindow() != nullptr, "the settings do not open");
    saveWindow(pageWindow(), folder / (name + "-7-settings.png"));
    const std::string before = stateOf(plugin);
    PostMessageW(pageWindow(), WM_KEYDOWN, VK_ESCAPE, 0);
    pump(0.4);
    require(pageWindow() == nullptr, "Escape does not close the settings");
    require(stateOf(plugin) == before, "looking at the settings changes them");

    // Presets > Save Preset…, the fifth from the end.
    const std::string savePreset = {'p', kUp, kUp, kUp, kUp, kUp, kEnter};
    useMenu(savePreset);
    require(pageWindow() != nullptr, "Save Preset does not ask for a name");
    type(L"P\u0159\u00EDklad 1?");
    saveWindow(pageWindow(), folder / (name + "-8-save.png"));
    SendMessageW(GetFocus(), WM_KEYDOWN, VK_RETURN, 0);
    pump(0.5);
    const std::filesystem::path presets = folder / "AppData" / "Kathos" / name / "Presets";
    require(std::filesystem::exists(presets / L"P\u0159\u00EDklad 1-.kathospreset"), "the preset is not saved");
    require(pageWindow() == nullptr, "the dialog stays");

    // The same name again asks first; Escape leaves it.
    useMenu(savePreset);
    type(L"P\u0159\u00EDklad 1-");
    SendMessageW(GetFocus(), WM_KEYDOWN, VK_RETURN, 0);
    pump(0.5);
    require(pageWindow() != nullptr, "a preset is replaced without a word");
    saveWindow(pageWindow(), folder / (name + "-9-replace.png"));
    PostMessageW(pageWindow(), WM_KEYDOWN, VK_ESCAPE, 0);
    pump(0.4);

    useMenu({kDown, kEnter});   // the first item
    require(pageWindow() != nullptr, "About does not open");
    saveWindow(pageWindow(), folder / (name + "-10-about.png"));
    PostMessageW(pageWindow(), WM_KEYDOWN, VK_ESCAPE, 0);
    pump(0.4);
    require(pageWindow() == nullptr, "Escape does not close About");

    // Dark, with the settings open while the project's state comes in.
    // The fourth item, after About, Freeze and Presets: its letter may be another's too.
    useMenu({kDown, kDown, kDown, kDown, kEnter});
    require(pageWindow() != nullptr, "Settings in the menu does not open them");
    loadState(plugin, "appearance=2\n");
    pump(0.5);
    saveWindow(pageWindow(), folder / (name + "-11-settings-dark.png"));
    saveWindow(g_window, folder / (name + "-12-dark.png"));
    measureWhileMoving(name);
    dragSliders(plugin);
    // It stays open: the editor may go with it.
}

// Kathos Suite: its panels, their toolbars, the gaps between them and the tabs of
// the settings.
void useSuite(const clap_plugin* plugin, const std::filesystem::path& folder, const std::string& name) {
    const std::vector<std::wstring> all{L"Analyzer", L"Vectorscope", L"Spectrogram", L"Meter", L"Tuner", L"Compass", L"Waveform"};
    const auto shown = [&all] { return std::count_if(all.begin(), all.end(), [](const auto& t) { return panelWindow(t) != nullptr; }); };
    // The Meter beside other panels: a new suite has it along the top.
    loadState(plugin, "layout.count=7\nlayout.0.kind=1\nlayout.0.value=7574\n"
                      "layout.1.kind=2\nlayout.1.value=5207\nlayout.2.kind=0\nlayout.2.value=2\n"
                      "layout.3.kind=0\nlayout.3.value=0\nlayout.4.kind=2\nlayout.4.value=5209\n"
                      "layout.5.kind=0\nlayout.5.value=1\nlayout.6.kind=0\nlayout.6.value=3\n");
    pump(0.5);
    const auto before = shown();
    require(before >= 3, "only " + std::to_string(before) + " panels");
    const HWND suite = editorWindow();
    const HWND meter = panelWindow(L"Meter");
    require(meter != nullptr, "no Meter panel");

    // The gap beside the meter, taken from within the meter.
    RECT place{};
    GetWindowRect(meter, &place);
    MapWindowPoints(nullptr, suite, reinterpret_cast<POINT*>(&place), 2);
    const SIZE whole = sizeOf(suite), was = sizeOf(meter);
    const bool gapLeft = place.left > 0;
    require(gapLeft || place.right < whole.cx, "the Meter fills the window");
    const int y = was.cy / 2, gapX = gapLeft ? 1 : was.cx - 2, inSuite = gapLeft ? place.left : place.right;
    SendMessageW(meter, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(gapX, y));
    require(GetCapture() == suite, "the gap beside the Meter does not take the mouse");
    const int to = inSuite + (gapLeft ? -60 : 60);
    SendMessageW(suite, WM_MOUSEMOVE, MK_LBUTTON, MAKELPARAM(to, place.top + y));
    SendMessageW(suite, WM_LBUTTONUP, 0, MAKELPARAM(to, place.top + y));
    pump(0.4);
    require(sizeOf(meter).cx > was.cx + 40, "dragging the gap does not widen the Meter");
    saveWindow(g_window, folder / (name + "-5-gap.png"));

    // The meter's handle, let go at the top edge. Its toolbar is in its corner:
    // Move, Hide, Freeze, Settings.
    constexpr int kButtonY = 8 + 15, kApart = 36, kFromRight = 8 + 15;
    const auto buttonX = [](HWND panel, int fromLast) { return static_cast<int>(sizeOf(panel).cx) - kFromRight - fromLast * kApart; };
    SendMessageW(meter, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(buttonX(meter, 3), kButtonY));
    require(GetCapture() == suite, "the handle does not take the Meter along");
    SendMessageW(suite, WM_MOUSEMOVE, MK_LBUTTON, MAKELPARAM(whole.cx / 2, 4));
    pump(0.3);
    SendMessageW(suite, WM_LBUTTONUP, 0, MAKELPARAM(whole.cx / 2, 4));
    pump(0.5);
    require(sizeOf(meter).cx == whole.cx, "the Meter does not go to the top");
    saveWindow(g_window, folder / (name + "-6-moved.png"));

    click(meter, buttonX(meter, 1), kButtonY);
    require(frozen(plugin), "Freeze in a panel does nothing");
    click(meter, buttonX(meter, 1), kButtonY);

    // Its tab, then the first one, General.
    click(meter, buttonX(meter, 0), kButtonY);
    require(pageWindow() != nullptr, "the settings do not open");
    saveWindow(pageWindow(), folder / (name + "-7-settings.png"));
    measureWhileMoving(name);
    dragSliders(plugin);
    PostMessageW(pageWindow(), WM_KEYDOWN, VK_ESCAPE, 0);
    pump(0.4);
    if (const HWND scope = panelWindow(L"Vectorscope")) {
        click(scope, buttonX(scope, 0), kButtonY);
        dragSliders(plugin);
        PostMessageW(pageWindow(), WM_KEYDOWN, VK_ESCAPE, 0);
        pump(0.4);
    }

    click(meter, buttonX(meter, 2), kButtonY);
    require(panelWindow(L"Meter") == nullptr && shown() == before - 1, "Hide does not hide the Meter");
    saveWindow(g_window, folder / (name + "-8-hidden.png"));

    // The Tuner above the Spectrogram runs along its time. Hidden, the
    // Spectrogram is gone when the Tuner is drawn at its new size.
    loadState(plugin, "layout.count=3\nlayout.0.kind=2\nlayout.0.value=5000\nlayout.1.kind=0\nlayout.1.value=4\n"
                      "layout.2.kind=0\nlayout.2.value=2\n");
    pump(0.5);
    const HWND tuner = panelWindow(L"Tuner");
    require(panelWindow(L"Spectrogram") && tuner && shown() == 2, "the Tuner and the Spectrogram alone do not show");
    const LONG tunerHeight = sizeOf(tuner).cy;
    loadState(plugin, "layout.count=1\nlayout.0.kind=0\nlayout.0.value=4\n");
    pump(0.4);
    require(panelWindow(L"Spectrogram") == nullptr && sizeOf(tuner).cy > tunerHeight, "the Tuner does not take the Spectrogram's place");
    saveWindow(g_window, folder / (name + "-9-tuner.png"));

    // The Waveform above the Spectrogram: the song's bars in the same places in both.
    loadState(plugin, "layout.count=3\nlayout.0.kind=2\nlayout.0.value=5000\nlayout.1.kind=0\nlayout.1.value=6\n"
                      "layout.2.kind=0\nlayout.2.value=2\nwaveform.beat_lines=1\nspectrogram.beat_lines=1\n");
    pump(6.0);
    require(panelWindow(L"Waveform") && panelWindow(L"Spectrogram") && shown() == 2, "the Waveform and the Spectrogram alone do not show");
    saveWindow(g_window, folder / (name + "-10-bars.png"));

    // Two rows with their dividers in line: after the mouse has rested on one for
    // three seconds both move. Before, only the one.
    loadState(plugin, "layout.count=7\nlayout.0.kind=2\nlayout.0.value=5000\nlayout.1.kind=1\nlayout.1.value=5000\n"
                      "layout.2.kind=0\nlayout.2.value=6\nlayout.3.kind=0\nlayout.3.value=1\nlayout.4.kind=1\nlayout.4.value=5000\n"
                      "layout.5.kind=0\nlayout.5.value=2\nlayout.6.kind=0\nlayout.6.value=0\n");
    pump(1.0);
    const HWND above = panelWindow(L"Waveform"), below = panelWindow(L"Spectrogram");
    require(above && below && sizeOf(above).cx == sizeOf(below).cx, "the two rows do not have the same divider");
    const auto dragLine = [&](double rest) {
        RECT row{};
        GetWindowRect(above, &row);
        const POINT on{row.right, (row.top + row.bottom) / 2};
        SetCursorPos(on.x, on.y);
        pump(rest);
        POINT now{};
        GetCursorPos(&now);
        const HWND under = WindowFromPoint(on);
        const bool there = now.x == on.x && now.y == on.y && (under == suite || IsChild(suite, under));
        POINT at = on;
        ScreenToClient(above, &at);
        SendMessageW(above, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(at.x - 1, at.y));
        require(GetCapture() == suite, "the divider does not take the mouse");
        // The real mouse goes along: with the divider held Windows says where that is
        // too, and the divider would follow it back.
        at = {on.x - 100, on.y};
        SetCursorPos(at.x, at.y);
        ScreenToClient(suite, &at);
        SendMessageW(suite, WM_MOUSEMOVE, MK_LBUTTON, MAKELPARAM(at.x, at.y));
        pump(0.1);
        SendMessageW(suite, WM_LBUTTONUP, 0, MAKELPARAM(at.x, at.y));
        pump(0.3);
        return there;
    };
    const LONG wide = sizeOf(below).cx;
    const bool mouseWorks = dragLine(3.6);
    saveWindow(g_window, folder / (name + "-11-line.png"));
    require(sizeOf(above).cx < wide - 80, "the divider does not move");
    if (mouseWorks) require(sizeOf(below).cx == sizeOf(above).cx, "the line of dividers does not move as one");
    else std::printf("  the mouse cannot be put over the window here: the line is not tried\n");
    const LONG belowNow = sizeOf(below).cx;
    dragLine(0.2);
    require(sizeOf(below).cx == belowNow, "without a rest both dividers move");
}

struct Editor {
    const clap_plugin* plugin;
    const clap_plugin_gui* gui;

    void open(double scale) {
        require(gui->is_api_supported(plugin, CLAP_WINDOW_API_WIN32, false), "no Win32 editor");
        require(gui->create(plugin, CLAP_WINDOW_API_WIN32, false), "create");
        require(gui->set_scale(plugin, scale), "set_scale");
        uint32_t width = 0, height = 0;
        size(width, height);
        resizeWindowTo(width, height);
        clap_window parent{};
        parent.api = CLAP_WINDOW_API_WIN32;
        parent.win32 = g_window;
        require(gui->set_parent(plugin, &parent), "set_parent");
        require(gui->show(plugin), "show");
        pump(1.5);
    }

    void size(uint32_t& width, uint32_t& height) const { require(gui->get_size(plugin, &width, &height), "get_size"); }

    void expect(uint32_t width, uint32_t height, const char* what) const {
        uint32_t w = 0, h = 0;
        size(w, h);
        require(w == width && h == height, std::string(what) + ": the editor is " + std::to_string(w) + " x " + std::to_string(h));
    }
};

// The plugin of `path`, playing: use(plugin, editor) is called with it.
template <class Use>
void withPlugin(const std::filesystem::path& path, Use&& use) {
    const HMODULE module = LoadLibraryW(std::filesystem::absolute(path).wstring().c_str());
    require(module != nullptr, "LoadLibrary: error " + std::to_string(GetLastError()));
    const auto* entry = reinterpret_cast<const clap_plugin_entry*>(reinterpret_cast<void*>(GetProcAddress(module, "clap_entry")));
    require(entry && entry->init(path.string().c_str()), "clap_entry");
    const auto* factory = static_cast<const clap_plugin_factory*>(entry->get_factory(CLAP_PLUGIN_FACTORY_ID));
    require(factory && factory->get_plugin_count(factory) > 0, "no plugin");
    const clap_host host{CLAP_VERSION_INIT, nullptr, "kathos-snapshot", "", "", "1", hostExtension,
                         [](const clap_host*) {}, [](const clap_host*) {}, [](const clap_host*) {}};
    const clap_plugin* plugin = factory->create_plugin(factory, &host, factory->get_plugin_descriptor(factory, 0)->id);
    require(plugin && plugin->init(plugin) && plugin->activate(plugin, kSampleRate, 1, kBlock), "the plugin does not start");
    std::atomic<bool> stop{false};
    std::thread audio([&] { play(plugin, stop); });

    std::string failure;
    try {
        Editor editor{plugin, static_cast<const clap_plugin_gui*>(plugin->get_extension(plugin, CLAP_EXT_GUI))};
        require(editor.gui != nullptr, "no editor");
        use(plugin, editor);
    } catch (const std::exception& e) {
        failure = e.what();
    }
    stop.store(true);
    audio.join();
    if (!failure.empty()) throw std::runtime_error(failure);
    plugin->deactivate(plugin);
    plugin->destroy(plugin);
    entry->deinit();
    FreeLibrary(module);
}

void snapshot(const std::filesystem::path& path, const std::filesystem::path& folder) {
    withPlugin(path, [&](const clap_plugin* plugin, Editor& editor) {
        try {
            const std::string name = path.stem().string();
            editor.open(1.0);
            uint32_t width = 0, height = 0;
            editor.size(width, height);
            save(width, height, folder / (name + "-1-opened.png"));
            // The Meter's loudness trace with the mouse over its right end, the real
            // one too, or Windows says at once that it has left.
            if (name == "Kathos Meter") {
                pump(2.0);
                POINT at{static_cast<LONG>(width) - 12, 0};
                for (LONG y = static_cast<LONG>(height) * 6 / 10; y < static_cast<LONG>(height) * 8 / 10; y += 4) {
                    at.y = y;
                    POINT onScreen = at;
                    ClientToScreen(editorWindow(), &onScreen);
                    SetCursorPos(onScreen.x, onScreen.y);
                    SendMessageW(editorWindow(), WM_MOUSEMOVE, 0, MAKELPARAM(at.x, at.y));
                    pump(0.05);
                    save(width, height, folder / (name + "-1-trace-" + std::to_string(y) + ".png"));
                }
            }
            // The song's bars and beats, which are off to begin with: a few seconds of them.
            if (name == "Kathos Waveform" || name == "Kathos Spectrogram") {
                loadState(plugin, "beat_lines=1\n");
                pump(4.0);
                save(width, height, folder / (name + "-1-bars.png"));
            }
            // The Tuner's bass line, which is not what its history shows to begin with.
            if (name == "Kathos Tuner") {
                g_slidingBass.store(true);
                loadState(plugin, "history_shows=1\n");
                pump(4.0);
                save(width, height, folder / (name + "-1-bass.png"));
                g_slidingBass.store(false);
                loadState(plugin, "history_shows=0\n");
            }

            // The Suite does not get that small.
            const bool suite = editorWindow() != panelWindow(L"Analyzer") && panelWindow(L"Analyzer") != nullptr;
            const uint32_t w = suite ? 1000 : 600, h = suite ? 600 : 450;
            resizeWindowTo(w, h);
            require(editor.gui->set_size(plugin, w, h), "set_size");
            editor.expect(w, h, "resized");
            pump(0.5);
            save(w, h, folder / (name + "-2-resized.png"));

            // Moved to a finer screen: as many points, more pixels.
            require(editor.gui->set_scale(plugin, 1.5), "set_scale");
            editor.expect(w * 3 / 2, h * 3 / 2, "at 150 %");
            pump(0.5);
            save(w * 3 / 2, h * 3 / 2, folder / (name + "-3-scaled.png"));

            editor.gui->destroy(plugin);
            pump(0.2);
            editor.open(1.0);
            editor.expect(w, h, "opened again");
            save(w, h, folder / (name + "-4-again.png"));

            measureFrames(name);
            if (suite) useSuite(plugin, folder, name);
            else use(plugin, folder, name);
            editor.gui->destroy(plugin);
            pump(0.2);
            require(pageWindow() == nullptr, "the settings outlive the editor");
            editor.open(1.0);

            // The host's window can go first.
            DestroyWindow(g_window);
            pump(0.2);
            editor.gui->destroy(plugin);
        } catch (const std::exception&) {
            // What was there instead.
            try {
                if (pageWindow()) saveWindow(pageWindow(), folder / (path.stem().string() + "-failed.png"));
                for (const auto& file : std::filesystem::recursive_directory_iterator(folder)) {
                    std::printf("  %s\n", reinterpret_cast<const char*>(file.path().u8string().c_str()));
                }
            } catch (const std::exception& e2) {
                std::printf("%s\n", e2.what());
            }
            throw;
        }
    });
}

void frames(const std::filesystem::path& path) {
    withPlugin(path, [&](const clap_plugin*, Editor& editor) {
        editor.open(1.0);
        measureFrames(path.stem().string());
        editor.gui->destroy(editor.plugin);
        pump(0.2);
    });
}

// The functions `thread` is in, by name where there is a .pdb.
void printStack(HANDLE thread, CONTEXT context) {
    const HANDLE process = GetCurrentProcess();
    SymSetOptions(SYMOPT_LOAD_LINES | SYMOPT_UNDNAME);
    SymInitialize(process, nullptr, TRUE);
    STACKFRAME64 at{};
    at.AddrPC = {context.Rip, 0, AddrModeFlat};
    at.AddrFrame = {context.Rbp, 0, AddrModeFlat};
    at.AddrStack = {context.Rsp, 0, AddrModeFlat};
    for (int i = 0; i < 60 && StackWalk64(IMAGE_FILE_MACHINE_AMD64, process, thread, &at, &context, nullptr,
                                          SymFunctionTableAccess64, SymGetModuleBase64, nullptr); ++i) {
        const DWORD64 address = at.AddrPC.Offset;
        IMAGEHLP_MODULE64 module{};
        module.SizeOfStruct = sizeof module;
        SymGetModuleInfo64(process, address, &module);
        alignas(SYMBOL_INFO) char room[sizeof(SYMBOL_INFO) + 512] = {};
        auto* symbol = reinterpret_cast<SYMBOL_INFO*>(room);
        symbol->SizeOfStruct = sizeof(SYMBOL_INFO);
        symbol->MaxNameLen = 511;
        IMAGEHLP_LINE64 line{};
        line.SizeOfStruct = sizeof line;
        DWORD64 into = 0;
        DWORD column = 0;
        const bool named = SymFromAddr(process, address, &into, symbol);
        const bool placed = SymGetLineFromAddr64(process, address, &column, &line);
        std::printf("  %s+%llx %s %s:%lu\n", module.ModuleName, static_cast<unsigned long long>(address - module.BaseOfImage),
                    named ? symbol->Name : "", placed ? line.FileName : "", placed ? line.LineNumber : 0ul);
    }
    std::fflush(stdout);
}

// Called at once, as windows' procedures may swallow it.
LONG WINAPI crashed(EXCEPTION_POINTERS* what) {
    const DWORD code = what->ExceptionRecord->ExceptionCode;
    const std::set<DWORD> fatal{EXCEPTION_ACCESS_VIOLATION, EXCEPTION_ILLEGAL_INSTRUCTION, EXCEPTION_INT_DIVIDE_BY_ZERO,
                                EXCEPTION_STACK_OVERFLOW, EXCEPTION_BREAKPOINT, 0xC0000374, 0xC0000409};
    if (fatal.count(code) == 0) return EXCEPTION_CONTINUE_SEARCH;
    std::printf("crashed: %08lx\n", code);
    printStack(GetCurrentThread(), *what->ContextRecord);
    TerminateProcess(GetCurrentProcess(), 3);
    return EXCEPTION_CONTINUE_SEARCH;
}

// Ends the program when `thread`, the one with the windows, has dealt with no
// message for this long, and prints where it is: three times, a second apart.
void watch(HANDLE thread) {
    constexpr int kPatience = 20;
    uint64_t last = 0;
    for (int still = 0;; ++still) {
        std::this_thread::sleep_for(std::chrono::seconds(1));
        const uint64_t now = g_alive.load();
        if (now != last) still = 0;
        last = now;
        if (still < kPatience) continue;
        std::printf("hangs\n");
        CONTEXT context{};
        context.ContextFlags = CONTEXT_FULL;
        SuspendThread(thread);
        const bool known = GetThreadContext(thread, &context);
        if (known) printStack(thread, context);
        ResumeThread(thread);
        if (still >= kPatience + 2) TerminateProcess(GetCurrentProcess(), 4);
    }
}

// A Suite preset's text with every panel in theme `index`, as Suite Theme does it.
std::string inTheme(const std::string& text, int index) {
    using namespace kathos;
    const char* const keys[] = {"spectrum.", "scope.", "spectrogram.", "meter.", "tuner.", "compass.", "waveform."};
    spectrum::SpectrumSettings spectrum;
    scope::ScopeSettings scope;
    spectrogram::SpectrogramSettings spectrogram;
    meter::MeterSettings meter;
    tuner::TunerSettings tuner;
    compass::CompassSettings compass;
    waveform::WaveformSettings waveform;
    const auto read = [&text](auto& settings, const char* key) { decodeSettings(withoutKeyPrefix(text, key), settings); };
    read(spectrum, keys[0]);
    read(scope, keys[1]);
    read(spectrogram, keys[2]);
    read(meter, keys[3]);
    read(tuner, keys[4]);
    read(compass, keys[5]);
    read(waveform, keys[6]);
    suite::applyTheme(index, spectrum, scope, spectrogram, meter, tuner, compass, waveform);
    // The window's size and the arrangement stay.
    std::string out;
    std::istringstream lines(text);
    for (std::string line; std::getline(lines, line);) {
        if (std::none_of(std::begin(keys), std::end(keys), [&](const char* key) { return line.rfind(key, 0) == 0; })) out += line + "\n";
    }
    return out + withKeyPrefix(encodeSettings(spectrum), keys[0]) + withKeyPrefix(encodeSettings(scope), keys[1]) +
           withKeyPrefix(encodeSettings(spectrogram), keys[2]) + withKeyPrefix(encodeSettings(meter), keys[3]) +
           withKeyPrefix(encodeSettings(tuner), keys[4]) + withKeyPrefix(encodeSettings(compass), keys[5]) +
           withKeyPrefix(encodeSettings(waveform), keys[6]);
}

// The preset without `panel`.
std::string without(const std::string& text, int panel) {
    kathos::suite::Layout layout;
    layout.decode(text);
    layout.remove(panel);
    std::string out = layout.encode();
    std::istringstream lines(text);
    for (std::string line; std::getline(lines, line);) {
        if (line.rfind("layout.", 0) != 0) out += line + "\n";
    }
    return out;
}

void presets(const std::filesystem::path& path) {
    withPlugin(path, [&](const clap_plugin* plugin, Editor& editor) {
        editor.open(1.0);
        const auto show = [&](const std::string& name, const std::string& text, double seconds) {
            loadState(plugin, text);
            const auto size = [&text](const char* key, uint32_t otherwise) {
                const size_t at = text.find(key);
                return at == std::string::npos ? otherwise : static_cast<uint32_t>(std::stoul(text.substr(at + std::strlen(key))));
            };
            const uint32_t width = size("editor_width=", 1600), height = size("editor_height=", 900);
            resizeWindowTo(width, height);
            require(editor.gui->set_size(plugin, width, height), "set_size");
            pump(2.0);
            measureFrames(name, seconds);
        };
        const std::string bottom = std::string(kSuiteLayoutBottomMeter) + kSuiteSettingsLongMeter;
        const std::pair<const char*, std::string> all[] = {
            {"Horizontal", kSuitePresetHorizontal},
            {"Vertical", kSuitePresetVertical},
            {"Meter on Top", std::string(kSuiteLayoutTopMeter) + kSuiteSettingsLongMeter},
            {"Meter at the Bottom", bottom},
            {"Tuner and Compass", kSuitePresetVerticalTuner},
            {"Classic", kSuitePresetClassic},
            {"Thin Strip", kSuitePresetThin},
            {"Thin Strip, Analog VU", kSuitePresetThinVu},
        };
        for (const auto& [name, text] : all) show(name, text, 5.0);

        // Twice each, in turns: what comes and goes by itself is not the theme's.
        constexpr int kAmber = 12, kGreen = 2;
        for (const int theme : {kAmber, kGreen, kAmber, kGreen}) {
            show(std::string("Meter at the Bottom in ") + kathos::suite::themeName(theme), inTheme(bottom, theme), 5.0);
        }
        // Long enough for auto gain to move.
        show("Meter at the Bottom for longer", bottom, 25.0);
        const std::pair<const char*, int> panels[] = {
            {"Analyzer", kathos::suite::PanelSpectrum},       {"Vectorscope", kathos::suite::PanelScope},
            {"Spectrogram", kathos::suite::PanelSpectrogram}, {"Meter", kathos::suite::PanelMeter},
            {"Waveform", kathos::suite::PanelWaveform}};
        for (const auto& [name, panel] : panels) {
            show(std::string("Meter at the Bottom without the ") + name, without(bottom, panel), 5.0);
        }
        editor.gui->destroy(plugin);
        pump(0.2);
    });
}

} // namespace

int main(int argc, char* argv[]) {
    if (argc != 3) {
        std::fprintf(stderr, "usage: kathos-snapshot <plugin.clap> <folder>\n       kathos-snapshot frames <plugin.clap>\n"
                             "       kathos-snapshot presets <Kathos Suite.clap>\n");
        return 2;
    }
    AddVectoredExceptionHandler(1, crashed);
    HANDLE windows = nullptr;
    DuplicateHandle(GetCurrentProcess(), GetCurrentThread(), GetCurrentProcess(), &windows, 0, FALSE, DUPLICATE_SAME_ACCESS);
    std::thread(watch, windows).detach();
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    if (FAILED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED))) return 1;
    WNDCLASSEXW c{};
    c.cbSize = sizeof c;
    c.lpfnWndProc = hostProcedure;
    c.hInstance = GetModuleHandleW(nullptr);
    c.lpszClassName = L"KathosSnapshot";
    RegisterClassExW(&c);
    g_window = CreateWindowExW(0, c.lpszClassName, L"kathos-snapshot", WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, 40, 40, 400, 400,
                               nullptr, nullptr, c.hInstance, nullptr);
    ShowWindow(g_window, SW_SHOWNORMAL);
    try {
        if (std::strcmp(argv[1], "frames") == 0) {
            frames(argv[2]);
            return 0;
        }
        if (std::strcmp(argv[1], "presets") == 0) {
            presets(argv[2]);
            return 0;
        }
        const std::filesystem::path folder(argv[2]);
        const std::filesystem::path data = std::filesystem::absolute(folder) / "AppData";
        std::filesystem::remove_all(data);
        std::filesystem::create_directories(data);
        // Before the plugin is loaded: its C runtime takes the environment then.
        SetEnvironmentVariableW(L"APPDATA", data.wstring().c_str());
        snapshot(argv[1], folder);
    } catch (const std::exception& e) {
        std::fprintf(stderr, "%s\n", e.what());
        return 1;
    }
    return 0;
}
