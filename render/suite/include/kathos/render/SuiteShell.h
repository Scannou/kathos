//
//  SuiteShell.h
//  kathos-render
//
//  The system's side of Kathos Suite's editor: one pane per shown panel, placed
//  as a kathos::suite::Layout says, with a divider to drag between neighbours,
//  a handle on each panel to drag it somewhere else and a resize grip. It edits
//  nothing itself: it reports the arrangement the user asks for and shows the
//  one it is given. One implementation per system, chosen by the build. Main
//  thread only.
//

#pragma once

#include "kathos/render/Canvas.h"
#include "kathos/render/EditorShell.h"
#include "kathos/render/Menu.h"
#include "kathos/render/PresetMenu.h"

#include <kathos/suite/SuiteLayout.h>

#include <cstdint>
#include <functional>
#include <memory>
#include <string>

namespace kathos::ui {

// What the shell asks of the suite's editor.
class SuiteClient {
public:
    // A divider was dragged, a panel dropped or hidden: the arrangement asked for.
    virtual void editLayout(const suite::Layout& layout) = 0;
    // The grip was dragged: ask the host for this size. False if refused.
    virtual bool requestResize(Size size) = 0;
    // What a panel's right-click menu has after the panel's own items; `dialogs`
    // are over that panel.
    virtual Menu suiteItems(std::shared_ptr<PresetDialogs> dialogs) = 0;

protected:
    ~SuiteClient() = default;
};

class SuiteShell {
public:
    // `info`: the suite's own.
    SuiteShell(SuiteClient& client, Size size, const EditorInfo& info);
    // The panels' editors go first.
    ~SuiteShell();
    SuiteShell(const SuiteShell&) = delete;
    SuiteShell& operator=(const SuiteShell&) = delete;

    // As kathos::Editor has them.
    bool attach(void* parent);
    void setSize(Size size);
    Size size() const;
    void setScale(double scale);
    void setVisible(bool visible);
    void* view() const;
    // One window for the settings of every panel, a tab each.
    void* settingsWindow() const;

    // The arrangement shown. The editors of panels not in it are gone already.
    void setLayout(const suite::Layout& layout);
    Size paneSize(int panel) const;
    // Make `editor` that of a pane, in place of an editor of its own: it has no
    // grip, its settings are a tab of the suite's and it can be moved and hidden.
    // `name` is the panel's. Then the editor attaches to pane().
    void addPanel(int panel, const std::string& name, EditorShell& editor);
    void* pane(int panel) const;

    // Run `work` after the current event, if this is still there: safe from a
    // menu of a panel the work removes.
    void later(std::function<void()> work);
    // The largest editor that fits the screen the window is on, leaving room
    // for a title bar; zero when unknown.
    Size screenRoom() const;
    // `light` and `dark`: the mark's colour per appearance (ARGB).
    void showAbout(uint32_t light, uint32_t dark);

private:
    struct Native;
    std::unique_ptr<Native> _native;
};

} // namespace kathos::ui
