//
//  main.cpp
//  kathos-snapshot (Windows)
//
//  Loads a .clap, opens its editor in a window and plays a chord into it, as a
//  host does, and saves pictures of the window: as it opens, resized by the
//  host, at one and a half times the scale, and opened again. Fails when an
//  editor's size or its picture is not what it should be.
//
//  kathos-snapshot <plugin.clap> <folder>
//

#include "../../win/Png.h"

#include <clap/clap.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <set>
#include <stdexcept>
#include <string>
#include <thread>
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

void resizeWindowTo(uint32_t width, uint32_t height) {
    RECT r{0, 0, static_cast<LONG>(width), static_cast<LONG>(height)};
    AdjustWindowRect(&r, WS_OVERLAPPEDWINDOW, FALSE);
    SetWindowPos(g_window, nullptr, 0, 0, r.right - r.left, r.bottom - r.top, SWP_NOMOVE | SWP_NOZORDER);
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
        MSG m;
        while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) {
            TranslateMessage(&m);
            DispatchMessageW(&m);
        }
        MsgWaitForMultipleObjects(0, nullptr, FALSE, 5, QS_ALLINPUT);
    }
}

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
    auto next = std::chrono::steady_clock::now();
    while (!stop.load()) {
        for (uint32_t i = 0; i < kBlock; ++i, ++frame) {
            double v = 0.0;
            for (const double hz : notes) v += 0.08 * std::sin(6.283185307179586 * hz * static_cast<double>(frame) / kSampleRate);
            left[i] = right[i] = static_cast<float>(v);
        }
        clap_audio_buffer input{in, nullptr, 2, 0, 0}, output{out, nullptr, 2, 0, 0};
        clap_process process{};
        process.frames_count = kBlock;
        process.audio_inputs = &input;
        process.audio_outputs = &output;
        process.audio_inputs_count = process.audio_outputs_count = 1;
        process.in_events = &noEvents;
        process.out_events = &ignored;
        plugin->process(plugin, &process);
        next += std::chrono::duration_cast<std::chrono::steady_clock::duration>(std::chrono::duration<double>(kBlock / kSampleRate));
        std::this_thread::sleep_until(next);
    }
    plugin->stop_processing(plugin);
}

// The window's contents as the screen has them. Throws when they are blank.
void save(uint32_t width, uint32_t height, const std::filesystem::path& path) {
    RECT area{};
    GetClientRect(g_window, &area);
    require(area.right == static_cast<LONG>(width) && area.bottom == static_cast<LONG>(height),
            path.filename().string() + ": the window is " + std::to_string(area.right) + " x " + std::to_string(area.bottom));
    BITMAPINFO info{};
    info.bmiHeader = {sizeof info.bmiHeader, area.right, -area.bottom, 1, 32, BI_RGB, 0, 0, 0, 0, 0};
    void* bits = nullptr;
    const HDC screen = GetDC(nullptr);
    const HDC memory = CreateCompatibleDC(screen);
    const HBITMAP bitmap = CreateDIBSection(memory, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
    const HGDIOBJ old = SelectObject(memory, bitmap);
    const BOOL printed = PrintWindow(g_window, memory, PW_CLIENTONLY | PW_RENDERFULLCONTENT);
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
    require(printed && colours.size() > 50, path.filename().string() + ": there is no picture");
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

void snapshot(const std::filesystem::path& path, const std::filesystem::path& folder) {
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
        const std::string name = path.stem().string();
        editor.open(1.0);
        uint32_t width = 0, height = 0;
        editor.size(width, height);
        save(width, height, folder / (name + "-1-opened.png"));

        resizeWindowTo(600, 450);
        require(editor.gui->set_size(plugin, 600, 450), "set_size");
        editor.expect(600, 450, "resized");
        pump(0.5);
        save(600, 450, folder / (name + "-2-resized.png"));

        // Moved to a finer screen: as many points, more pixels.
        require(editor.gui->set_scale(plugin, 1.5), "set_scale");
        editor.expect(900, 675, "at 150 %");
        pump(0.5);
        save(900, 675, folder / (name + "-3-scaled.png"));

        editor.gui->destroy(plugin);
        pump(0.2);
        editor.open(1.0);
        editor.expect(600, 450, "opened again");
        save(600, 450, folder / (name + "-4-again.png"));

        // The host's window can go first.
        DestroyWindow(g_window);
        pump(0.2);
        editor.gui->destroy(plugin);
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

} // namespace

int main(int argc, char* argv[]) {
    if (argc != 3) {
        std::fprintf(stderr, "usage: kathos-snapshot <plugin.clap> <folder>\n");
        return 2;
    }
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    if (FAILED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED))) return 1;
    WNDCLASSEXW c{};
    c.cbSize = sizeof c;
    c.lpfnWndProc = DefWindowProcW;
    c.hInstance = GetModuleHandleW(nullptr);
    c.lpszClassName = L"KathosSnapshot";
    RegisterClassExW(&c);
    g_window = CreateWindowExW(0, c.lpszClassName, L"kathos-snapshot", WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, 40, 40, 400, 400,
                               nullptr, nullptr, c.hInstance, nullptr);
    ShowWindow(g_window, SW_SHOWNORMAL);
    try {
        const std::filesystem::path folder(argv[2]);
        std::filesystem::create_directories(folder);
        snapshot(argv[1], folder);
    } catch (const std::exception& e) {
        std::fprintf(stderr, "%s\n", e.what());
        return 1;
    }
    return 0;
}
