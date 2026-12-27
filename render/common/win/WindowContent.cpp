//
//  WindowContent.cpp
//  kathos-render
//

#include "WindowContent.h"

#include <algorithm>
#include <utility>

namespace kathos::ui {

double RightEdge::needs(WindowContent& member, double natural) {
    _needs[&member] = natural;
    double most = 0.0;
    for (const auto& [m, need] : _needs) most = std::max(most, need);
    if (std::exchange(_most, most) != most) {
        for (const auto& [m, need] : _needs) {
            if (m != &member) m->_alignmentIsNew = true;
        }
    }
    return most;
}

WindowContent::~WindowContent() {
    if (_rightEdge) _rightEdge->remove(*this);
}

void WindowContent::setRightEdge(std::shared_ptr<RightEdge> edge) {
    if (edge == _rightEdge) return;
    if (_rightEdge) _rightEdge->remove(*this);
    _rightEdge = std::move(edge);
    _alignmentIsNew = true;
}

double WindowContent::rightInset(double natural) {
    return _rightEdge ? std::max(natural, _rightEdge->needs(*this, natural)) : natural;
}

void WindowContent::followAlignment() {
    if (std::exchange(_alignmentIsNew, false)) alignmentChanged();
}

} // namespace kathos::ui
