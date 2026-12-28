//
//  RightEdge.h
//  kathos-render
//
//  Plots stacked in one column of Kathos Suite end at the same x: each member
//  says how much room its labels need right of its plot, and every member
//  leaves the most any of them needs.
//

#pragma once

#include <map>

namespace kathos::ui {

class WindowContent;

class RightEdge {
public:
    // `member` needs `natural` points right of its plot; returns what the group
    // needs. When that changes, the others hear of it.
    double needs(WindowContent& member, double natural);
    void remove(WindowContent& member) { _needs.erase(&member); }

private:
    std::map<WindowContent*, double> _needs;
    double _most = 0.0;
};

} // namespace kathos::ui
