//
//  SuiteShell.cpp
//  kathos-render
//
//  SuiteShell on Windows: a child window in the host's, with the panels'
//  editors side by side in it. It shows through in the gaps between them; the
//  mouse near a gap, on the grip and on a panel's handle is its own.
//

#include "kathos/render/SuiteShell.h"

#include <EditorWindow.h>
#include <FrameClock.h>

#include "kathos/render/Controls.h"

#include <kathos/suite/SuiteDividers.h>

#include <windowsx.h>

#include <algorithm>
#include <cmath>
#include <deque>
#include <map>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

namespace kathos::ui {

namespace {

using suite::Layout;
using suite::SuiteDividers;

constexpr UINT kFrameMessage = WM_APP + 1;
constexpr UINT kWorkMessage = WM_APP + 2;
constexpr double kDividerGrab = 7.0;   // width of the strip that takes the mouse
constexpr double kLightWidth = 3.0;    // of a line of dividers about to move as one
constexpr double kHighlightInset = 4.0;
constexpr double kTitleBarRoom = 40.0;

COLORREF gapColour(bool dark) { return dark ? RGB(0x1E, 0x1E, 0x1E) : RGB(0xF2, 0xF2, 0xF2); }

// Lights up where a dragged panel would go, or a line of dividers: over
// everything, and not there for the mouse. `alpha`: 255 is solid.
class DropMark {
public:
    explicit DropMark(BYTE alpha = 90) : _alpha(alpha) {}
    ~DropMark() { hide(); }
    DropMark(const DropMark&) = delete;
    DropMark& operator=(const DropMark&) = delete;

    void show(HWND owner, const RECT& place) {
        if (!_window) {
            constexpr DWORD kStyle = WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW;
            _window = CreateWindowExW(kStyle, WindowClass<DropMark>::name().c_str(), L"", WS_POPUP, 0, 0, 0, 0,
                                      GetAncestor(owner, GA_ROOT), nullptr, thisModule(), nullptr);
            SetLayeredWindowAttributes(_window, 0, _alpha, LWA_ALPHA);
        }
        SetWindowPos(_window, HWND_TOP, place.left, place.top, place.right - place.left, place.bottom - place.top,
                     SWP_NOACTIVATE | SWP_SHOWWINDOW);
    }

    void hide() {
        if (_window) DestroyWindow(std::exchange(_window, nullptr));
    }

private:
    friend class WindowClass<DropMark>;
    static constexpr const wchar_t* kClassName = L"KathosDrop";
    static constexpr UINT kClassStyle = CS_HREDRAW | CS_VREDRAW;
    static LRESULT CALLBACK procedure(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
        if (message != WM_ERASEBKGND) return DefWindowProcW(window, message, wParam, lParam);
        RECT all{};
        GetClientRect(window, &all);
        FillRect(reinterpret_cast<HDC>(wParam), &all, GetSysColorBrush(COLOR_HIGHLIGHT));
        return 1;
    }

    WindowClass<DropMark> _class;
    const BYTE _alpha;
    HWND _window = nullptr;
};

} // namespace

struct SuiteShell::Native {
    SuiteClient& client;
    const EditorInfo info;

    static constexpr const wchar_t* kClassName = L"KathosSuite";
    static constexpr UINT kClassStyle = 0;
    WindowClass<Native> windowClass;
    HWND window = nullptr;
    Size size;
    double scale = 1.0;
    bool visible = true;
    bool dark = systemIsDark();

    Layout layout;
    Layout::Arrangement arrangement;
    std::map<int, EditorWindow*> editors;   // by panel
    SettingsTabs settings;
    uint32_t brandLight = 0xFF1B8A3A, brandDark = 0xFF4CFF7C;
    Dialogs dialogs;

    // What the mouse holds.
    enum class Holds { Nothing, Divider, Grip, Panel };
    Holds holds = Holds::Nothing;
    bool sideBySide = true;        // the divider moves left and right
    Point gripFrom;                // where the grip was taken
    Size gripSize;                 // and the size then
    int panel = 0;
    std::optional<Layout> drop;    // what letting the panel go here gives
    DropMark mark;
    SuiteDividers lines;
    std::vector<std::unique_ptr<DropMark>> lights;   // the line about to move as one

    std::vector<SuiteDividers::Inner> lastInner;

    std::deque<std::function<void()>> work;
    std::unique_ptr<FrameClock> clock;   // while the window shows

    Native(SuiteClient& c, Size s, const EditorInfo& i)
        : client(c), info(i), size(s), settings("Kathos " + i.title + " Settings"),
          dialogs([this] { return Colour(dark ? brandDark : brandLight); }, [this] { return dark; }) {}

    ~Native() { closeWindow(); }

    int pixels(double points) const { return static_cast<int>(std::lround(points * scale)); }

    // --- The window ---

    bool attach(HWND parent) {
        if (!parent) return false;
        if (window) closeWindow();
        CreateWindowExW(0, WindowClass<Native>::name().c_str(), wide(info.title).c_str(),
                        WS_CHILD | WS_CLIPSIBLINGS | WS_CLIPCHILDREN, 0, 0, pixels(size.w), pixels(size.h), parent, nullptr,
                        thisModule(), this);
        if (!window) return false;
        // Those whose window went with the last one.
        for (const auto& [id, editor] : editors) {
            if (!editor->window()) editor->attach(window);
        }
        showWindow();
        if (!work.empty()) PostMessageW(window, kWorkMessage, 0, 0);
        return true;
    }

    void showWindow() {
        if (!window) return;
        ShowWindow(window, visible ? SW_SHOWNA : SW_HIDE);
        if (!visible) clock.reset();
        else if (!clock) clock = std::make_unique<FrameClock>(window, kFrameMessage);
    }

    // All panels are drawn first and then shown together, so that they reach the
    // screen in the same refresh.
    void frame() {
        if (!clock) return;   // hidden since it was sent
        const double now = clock->time();
        followMouse(now);
        for (const auto& [id, editor] : editors) editor->frame(now);
        for (const auto& [id, editor] : editors) editor->showFrame();
        if (clock) clock->done();
    }

    void closeWindow() {
        if (window) DestroyWindow(window);   // see WM_DESTROY
    }

    void resize() {
        if (window) {
            SetWindowPos(window, nullptr, 0, 0, pixels(size.w), pixels(size.h), SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
        }
        arrange();
    }

    // --- The panels ---

    // A place in whole pixels, neighbours a pixel or more apart.
    RECT placeOf(const suite::Rect& r) const { return {pixels(r.x), pixels(r.y), pixels(r.x + r.w), pixels(r.y + r.h)}; }

    std::optional<suite::Rect> paneOf(int id) const {
        for (const Layout::Pane& p : arrangement.panes) {
            if (p.panel == id) return p.rect;
        }
        return std::nullopt;
    }

    void placeEditor(int id, EditorWindow& editor) {
        const auto pane = paneOf(id);
        if (!pane) return;
        const RECT r = placeOf(*pane);
        editor.setPlace({r.left, r.top}, {(r.right - r.left) / scale, (r.bottom - r.top) / scale});
        const bool corner = r.right >= pixels(size.w) && r.bottom >= pixels(size.h);
        editor.setPaneState(layout.count() > 1, corner);
    }

    void arrange() {
        arrangement = layout.arrange(size.w, size.h);
        for (const auto& [id, editor] : editors) placeEditor(id, *editor);
        showLines();
        lineUp();
        if (window) InvalidateRect(window, nullptr, TRUE);
    }

    // The dividers, those inside panels too, as long as their panel: then the rows'
    // dividers meet.
    std::vector<SuiteDividers::Inner> innerDividers() const {
        std::vector<SuiteDividers::Inner> inner;
        for (const Layout::Pane& p : arrangement.panes) {
            const auto editor = editors.find(p.panel);
            if (editor == editors.end()) continue;
            const WindowContent& content = editor->second->content();
            const Rect at = content.innerDivider();
            if (at.empty()) continue;
            SuiteDividers::Inner one{p.panel, !content.dragsUpDown(), p.rect};
            const auto [least, most] = content.innerDividerRange();
            const double origin = one.sideBySide ? p.rect.x : p.rect.y;
            if (one.sideBySide) {
                one.rect.x = origin + at.midX() - suite::kGap / 2.0;
                one.rect.w = suite::kGap;
            } else {
                one.rect.y = origin + at.midY() - suite::kGap / 2.0;
                one.rect.h = suite::kGap;
            }
            one.least = origin + least;
            one.most = origin + most;
            inner.push_back(one);
        }
        return inner;
    }

    void showLines() {
        lines.show(layout, size.w, size.h, innerDividers());
        light();
    }

    void light() {
        const std::vector<size_t>& lit = lines.lit();
        while (lights.size() > lit.size()) lights.pop_back();
        while (lights.size() < lit.size()) lights.push_back(std::make_unique<DropMark>(static_cast<BYTE>(230)));
        for (size_t i = 0; i < lit.size(); ++i) {
            const SuiteDividers::Bar& bar = lines.bars()[lit[i]];
            suite::Rect r = bar.rect;
            if (bar.sideBySide) {
                r.x = bar.middle() - kLightWidth / 2.0;
                r.w = kLightWidth;
            } else {
                r.y = bar.middle() - kLightWidth / 2.0;
                r.h = kLightWidth;
            }
            RECT place = placeOf(r);
            MapWindowPoints(window, nullptr, reinterpret_cast<POINT*>(&place), 2);
            lights[i]->show(window, place);
        }
    }

    // Every frame: whether the mouse rests on a divider, and whether a panel's own
    // has moved, as it lays itself out while it draws.
    void followMouse(double now) {
        const std::vector<SuiteDividers::Inner> inner = innerDividers();
        const auto same = [](const SuiteDividers::Inner& a, const SuiteDividers::Inner& b) {
            return a.panel == b.panel && a.sideBySide == b.sideBySide && a.rect.x == b.rect.x && a.rect.y == b.rect.y &&
                   a.rect.w == b.rect.w && a.rect.h == b.rect.h && a.least == b.least && a.most == b.most;
        };
        if (!std::equal(inner.begin(), inner.end(), lastInner.begin(), lastInner.end(), same)) {
            lastInner = inner;
            showLines();
        }
        if (holds != Holds::Nothing) return;
        POINT mouse{};
        GetCursorPos(&mouse);
        const HWND under = WindowFromPoint(mouse);
        const bool here = under == window || IsChild(window, under);
        const bool pressed = (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0;
        const Point at = pointAt(mouse);
        const bool came = lines.hover(here && !pressed && !onGrip(at) ? dividerAt(at) : std::nullopt, now);
        if (lines.tick(now) || came) light();
    }

    // Panels stacked in one column end their plots at the same x, and a Tuner's
    // history or a Waveform next to a Spectrogram runs along the same time.
    void lineUp() {
        std::map<int, std::shared_ptr<RightEdge>> edges;
        for (const std::vector<int>& column : suite::stackedColumns(arrangement)) {
            const auto edge = std::make_shared<RightEdge>();
            for (const int id : column) edges[id] = edge;
        }
        for (const auto& [id, editor] : editors) editor->content().setRightEdge(edges[id]);

        const auto spectrogram = editors.find(suite::PanelSpectrogram);
        for (const int id : {suite::PanelTuner, suite::PanelWaveform}) {
            const auto follower = editors.find(id);
            if (follower == editors.end()) continue;
            follower->second->content().timeAxis = nullptr;
            if (spectrogram == editors.end() || !suite::followsSpectrogram(arrangement, id)) continue;
            const double apart = paneOf(suite::PanelSpectrogram)->x - paneOf(id)->x;
            const WindowContent* source = &spectrogram->second->content();
            // Hidden, the Spectrogram goes before the panels are lined up again,
            // and they are drawn at their new sizes in between.
            follower->second->content().timeAxis = [source, life = source->life(), apart]() -> std::optional<TimeAxis> {
                if (life.expired()) return std::nullopt;
                const auto plot = source->timePlot();
                if (!plot) return std::nullopt;
                return TimeAxis{std::round(plot->plot.x + apart), std::round(plot->plot.maxX() + apart),
                                plot->pointsPerSecond, plot->delay};
            };
        }
    }

    void setLayout(const Layout& wanted) {
        layout = wanted;
        // A drag in flight was aimed at the old arrangement.
        drop.reset();
        mark.hide();
        std::erase_if(editors, [&](const auto& e) { return !layout.contains(e.first); });
        arrange();
    }

    void addPanel(int id, const std::string& name, EditorWindow& editor) {
        editors[id] = &editor;
        EditorPane pane;
        pane.settings = &settings;
        pane.order = id;
        pane.presetsTitle = name + " Presets";
        pane.items = [this](std::shared_ptr<PresetDialogs> over) { return client.suiteItems(std::move(over)); };
        pane.hide = [this, id] {
            Layout next = layout;
            if (next.remove(id)) later([this, next] { client.editLayout(next); });
        };
        pane.startMove = [this, id] { startMove(id); };
        pane.cursorAt = [this](POINT at) { return cursorAt(pointAt(at)); };
        pane.press = [this](POINT at) { return press(pointAt(at)); };
        editor.setPane(std::move(pane));
        editor.setScale(scale);
        placeEditor(id, editor);
        lineUp();
    }

    // --- Mouse ---

    Point pointAt(POINT screen) const {
        ScreenToClient(window, &screen);
        return {screen.x / scale, screen.y / scale};
    }

    std::optional<size_t> dividerAt(Point p) const {
        for (size_t i = 0; i < lines.bars().size(); ++i) {
            const SuiteDividers::Bar& d = lines.bars()[i];
            const double grow = (kDividerGrab - suite::kGap) / 2.0;
            const Rect r{d.rect.x, d.rect.y, d.rect.w, d.rect.h};
            if ((d.sideBySide ? r.inset(-grow, 0.0) : r.inset(0.0, -grow)).contains(p)) return i;
        }
        return std::nullopt;
    }

    bool onGrip(Point p) const { return p.x >= size.w - kGripSize && p.y >= size.h - kGripSize; }

    LPCWSTR cursorAt(Point p) const {
        if (onGrip(p)) return reinterpret_cast<LPCWSTR>(IDC_SIZENWSE);
        const auto d = dividerAt(p);
        if (!d) return nullptr;
        return reinterpret_cast<LPCWSTR>(lines.bars()[*d].sideBySide ? IDC_SIZEWE : IDC_SIZENS);
    }

    bool press(Point p) {
        if (onGrip(p)) {
            holds = Holds::Grip;
            gripFrom = p;
            gripSize = size;
        } else if (const auto d = dividerAt(p)) {
            holds = Holds::Divider;
            sideBySide = lines.bars()[*d].sideBySide;
            lines.take(*d, sideBySide ? p.x : p.y);
            for (const int id : lines.heldPanels()) {
                WindowContent& content = editors.at(id)->content();
                const Rect at = content.innerDivider();
                content.press({at.midX(), at.midY()});
            }
        } else {
            return false;
        }
        SetCapture(window);
        return true;
    }

    void startMove(int id) {
        holds = Holds::Panel;
        panel = id;
        drop.reset();
        SetCapture(window);
        SetCursor(LoadCursorW(nullptr, reinterpret_cast<LPCWSTR>(IDC_SIZEALL)));
    }

    void move(Point p) {
        switch (holds) {
            case Holds::Nothing: break;
            case Holds::Grip:
                client.requestResize({std::round(gripSize.w + p.x - gripFrom.x), std::round(gripSize.h + p.y - gripFrom.y)});
                break;
            case Holds::Divider: {
                const SuiteDividers::Move to = lines.drag(sideBySide ? p.x : p.y);
                for (const auto& [id, middle] : to.inner) {
                    const auto editor = editors.find(id);
                    const auto pane = paneOf(id);
                    if (editor == editors.end() || !pane) continue;
                    WindowContent& content = editor->second->content();
                    const Rect at = content.innerDivider();
                    content.drag(sideBySide ? Point{middle - pane->x, at.midY()} : Point{at.midX(), middle - pane->y});
                }
                if (to.layout) client.editLayout(*to.layout);
                break;
            }
            case Holds::Panel: aim(p); break;
        }
    }

    // Light up exactly where the panel would be.
    void aim(Point p) {
        drop = layout.dropped(panel, p.x, p.y, size.w, size.h);
        if (!drop) {
            mark.hide();
            return;
        }
        for (const Layout::Pane& pane : drop->arrange(size.w, size.h).panes) {
            if (pane.panel != panel) continue;
            RECT r = placeOf(pane.rect);
            const int inset = pixels(kHighlightInset);
            InflateRect(&r, -inset, -inset);
            MapWindowPoints(window, nullptr, reinterpret_cast<POINT*>(&r), 2);
            mark.show(window, r);
        }
    }

    void letGo() {
        const Holds held = std::exchange(holds, Holds::Nothing);
        mark.hide();
        // Taken first: showing the new arrangement forgets the drop.
        const std::optional<Layout> wanted = std::exchange(drop, std::nullopt);
        if (held == Holds::Divider) letLinesGo();
        if (held == Holds::Panel && wanted) client.editLayout(*wanted);
    }

    void letLinesGo() {
        if (lines.letGo()) light();
    }

    // --- Later ---

    void later(std::function<void()> what) {
        work.push_back(std::move(what));
        if (window) PostMessageW(window, kWorkMessage, 0, 0);
    }

    void doWork() {
        // What it does can end this.
        const std::deque<std::function<void()>> now = std::exchange(work, {});
        for (const auto& what : now) what();
    }

    // --- Messages ---

    static LRESULT CALLBACK procedure(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
        if (message == WM_NCCREATE) {
            auto* created = static_cast<Native*>(reinterpret_cast<CREATESTRUCTW*>(lParam)->lpCreateParams);
            created->window = window;
            SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(created));
        }
        auto* self = reinterpret_cast<Native*>(GetWindowLongPtrW(window, GWLP_USERDATA));
        if (!self) return DefWindowProcW(window, message, wParam, lParam);
        const Point at{GET_X_LPARAM(lParam) / self->scale, GET_Y_LPARAM(lParam) / self->scale};
        switch (message) {
            case WM_DESTROY:
                SetWindowLongPtrW(window, GWLP_USERDATA, 0);
                self->clock.reset();
                self->window = nullptr;
                self->holds = Holds::Nothing;
                self->mark.hide();
                self->lines.letGo();
                self->lights.clear();
                break;
            case kFrameMessage: self->frame(); return 0;
            case kWorkMessage: self->doWork(); return 0;
            case WM_ERASEBKGND: {
                RECT all{};
                GetClientRect(window, &all);
                self->dark = systemIsDark();
                const HBRUSH brush = CreateSolidBrush(gapColour(self->dark));
                FillRect(reinterpret_cast<HDC>(wParam), &all, brush);
                DeleteObject(brush);
                return 1;
            }
            case WM_LBUTTONDOWN: self->press(at); return 0;
            case WM_MOUSEMOVE: self->move(at); return 0;
            case WM_LBUTTONUP: {
                if (self->holds == Holds::Nothing) return 0;
                // First where it is let go, then the capture, which would forget it.
                const bool moved = self->holds == Holds::Panel;
                const Holds held = std::exchange(self->holds, Holds::Nothing);
                ReleaseCapture();
                self->holds = held;
                if (moved) self->aim(at);
                self->letGo();
                return 0;
            }
            case WM_CAPTURECHANGED:
                self->holds = Holds::Nothing;
                self->drop.reset();
                self->mark.hide();
                self->letLinesGo();
                return 0;
            case WM_SETCURSOR: {
                POINT mouse{};
                GetCursorPos(&mouse);
                const LPCWSTR shape = reinterpret_cast<HWND>(wParam) == window ? self->cursorAt(self->pointAt(mouse)) : nullptr;
                if (!shape) break;
                SetCursor(LoadCursorW(nullptr, shape));
                return 1;
            }
            default: break;
        }
        return DefWindowProcW(window, message, wParam, lParam);
    }
};

SuiteShell::SuiteShell(SuiteClient& client, Size size, const EditorInfo& info)
    : _native(std::make_unique<Native>(client, size, info)) {}

SuiteShell::~SuiteShell() = default;

bool SuiteShell::attach(void* parent) { return _native->attach(static_cast<HWND>(parent)); }

void SuiteShell::setSize(Size size) {
    _native->size = size;
    _native->resize();
}

Size SuiteShell::size() const { return _native->size; }

void SuiteShell::setScale(double scale) {
    _native->scale = scale;
    for (const auto& [id, editor] : _native->editors) editor->setScale(scale);
    _native->resize();
}

void SuiteShell::setVisible(bool visible) {
    _native->visible = visible;
    _native->showWindow();
}

void* SuiteShell::view() const { return _native->window; }
void* SuiteShell::settingsWindow() const { return &_native->settings; }
void SuiteShell::setLayout(const suite::Layout& layout) { _native->setLayout(layout); }

Size SuiteShell::paneSize(int panel) const {
    const auto pane = _native->paneOf(panel);
    return pane ? Size{pane->w, pane->h} : Size{};
}

void SuiteShell::addPanel(int panel, const std::string& name, EditorShell& editor) {
    _native->addPanel(panel, name, *static_cast<EditorWindow*>(editor.system()));
}

void* SuiteShell::pane(int) const { return _native->window; }
void SuiteShell::later(std::function<void()> work) { _native->later(std::move(work)); }

Size SuiteShell::screenRoom() const {
    if (!_native->window) return {};
    MONITORINFO info{};
    info.cbSize = sizeof info;
    GetMonitorInfoW(MonitorFromWindow(_native->window, MONITOR_DEFAULTTONEAREST), &info);
    const double scale = _native->scale;
    return {(info.rcWork.right - info.rcWork.left) / scale,
            std::max(0.0, (info.rcWork.bottom - info.rcWork.top) / scale - kTitleBarRoom)};
}

void SuiteShell::showAbout(uint32_t light, uint32_t dark) {
    _native->brandLight = light;
    _native->brandDark = dark;
    _native->dialogs.showAbout(_native->info, _native->window);
}

} // namespace kathos::ui
