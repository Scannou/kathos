//
//  SuiteDividers.h
//  kathos-core
//
//  Dragging the dividers of Kathos Suite: one at a time, which snaps into line
//  with another one it comes close to; or, after the mouse has rested on it for a
//  while, a whole line of them, the dividers of neighbouring rows (or columns)
//  that stand in line. That line lights up first. A panel can have a divider of
//  its own inside (Kathos Meter's, before its figures): it counts like the others.
//
//  The system's shell says where the mouse is and draws; what moves where is
//  decided here. Pure C++, no SDK.
//

#pragma once

#include "kathos/suite/SuiteLayout.h"

#include <cstddef>
#include <limits>
#include <optional>
#include <utility>
#include <vector>

namespace kathos::suite {

class SuiteDividers {
public:
    // How long the mouse rests on a divider until the whole line is taken with it.
    static constexpr double kRestSeconds = 3.0;
    // Dividers this close to each other stand in line: by hand they never met
    // exactly, and part by a few points as the window grows.
    static constexpr double kInLine = 12.0;
    // A divider dragged this close to another one's line jumps to it.
    static constexpr double kSnap = 6.0;
    // Between two dividers of a line the mouse crosses what is between the rows.
    static constexpr double kCrossingSeconds = 0.3;

    // A panel's own divider. `rect` in the suite's coordinates, as long as the
    // panel; its middle can be moved from `least` to `most`.
    struct Inner {
        int panel = 0;
        bool sideBySide = true;   // a vertical line
        Rect rect;
        double least = -std::numeric_limits<double>::infinity();
        double most = std::numeric_limits<double>::infinity();
    };
    // One divider: the arrangement's in its order, then the panels' own.
    struct Bar {
        bool sideBySide = true;
        Rect rect;
        std::optional<size_t> inner;   // index in the inner ones
        double middle() const { return sideBySide ? rect.x + rect.w / 2.0 : rect.y + rect.h / 2.0; }
    };

    // What is shown now. Keeps what is held and lit, as both survive a drag.
    void show(const Layout& layout, double width, double height, std::vector<Inner> inner);
    const std::vector<Bar>& bars() const { return _bars; }

    // The mouse is on this divider with no button down, or on none. Then tick()
    // now and then while resting(). Both return whether lit() changed.
    bool hover(std::optional<size_t> bar, double now);
    bool tick(double now);
    bool resting() const { return _over.has_value(); }
    // The whole line lights up: these are taken by the next press.
    const std::vector<size_t>& lit() const { return _lit; }

    // The button went down on a divider with the mouse at `position` along its
    // axis, the mouse went on, and the button is up.
    void take(size_t bar, double position);
    struct Move {
        std::optional<Layout> layout;                    // to show now, if it changed
        std::vector<std::pair<int, double>> inner;       // panels, and where the middle of their divider goes
    };
    Move drag(double position);
    // Returns whether lit() changed.
    bool letGo();
    bool held() const { return !_held.empty(); }
    // The panels whose own divider is held.
    std::vector<int> heldPanels() const;

    // The dividers in line with `bar`, itself among them.
    std::vector<size_t> lineOf(size_t bar) const;

private:
    double snapped(double position) const;

    Layout _layout;
    double _width = 0.0, _height = 0.0;
    Layout::Arrangement _arrangement;
    std::vector<Inner> _inner;
    std::vector<Bar> _bars;

    std::optional<size_t> _over;
    double _since = 0.0;
    std::optional<double> _leftAt;
    std::vector<size_t> _lit;

    std::vector<size_t> _held;
    double _grabbed = 0.0;   // from the divider's middle to the mouse
};

} // namespace kathos::suite
