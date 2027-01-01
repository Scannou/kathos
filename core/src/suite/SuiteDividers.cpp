//
//  SuiteDividers.cpp
//  kathos-core
//

#include "kathos/suite/SuiteDividers.h"

#include <algorithm>
#include <cmath>

namespace kathos::suite {

namespace {
    // Where a divider starts and ends along its line.
    std::pair<double, double> reach(const SuiteDividers::Bar& b) {
        return b.sideBySide ? std::pair{b.rect.y, b.rect.y + b.rect.h} : std::pair{b.rect.x, b.rect.x + b.rect.w};
    }

    bool contains(const std::vector<size_t>& all, size_t one) { return std::find(all.begin(), all.end(), one) != all.end(); }
}

void SuiteDividers::show(const Layout& layout, double width, double height, std::vector<Inner> inner) {
    const std::vector<int> panelsBefore = _layout.panels();
    const std::vector<Bar> barsBefore = std::move(_bars);
    const std::vector<Inner> innerBefore = std::move(_inner);
    _layout = layout;
    _width = width;
    _height = height;
    _arrangement = layout.arrange(width, height);
    _inner = std::move(inner);
    _bars.clear();
    for (const Layout::Divider& d : _arrangement.dividers) _bars.push_back({d.sideBySide, d.rect, std::nullopt});
    for (size_t i = 0; i < _inner.size(); ++i) _bars.push_back({_inner[i].sideBySide, _inner[i].rect, i});

    // Other panels: the numbers mean other dividers now. The same ones: a panel's
    // own can still have come or gone, as one gets too small for it.
    const bool same = panelsBefore == layout.panels();
    const auto now = [&](size_t bar) -> std::optional<size_t> {
        if (!same || bar >= barsBefore.size()) return std::nullopt;
        if (!barsBefore[bar].inner) return bar;
        const int panel = innerBefore[*barsBefore[bar].inner].panel;
        for (size_t i = 0; i < _bars.size(); ++i) {
            if (_bars[i].inner && _inner[*_bars[i].inner].panel == panel) return i;
        }
        return std::nullopt;
    };
    const auto follow = [&](std::vector<size_t>& bars) {
        std::vector<size_t> left;
        for (const size_t bar : bars) {
            if (const auto i = now(bar)) left.push_back(*i);
        }
        bars = std::move(left);
    };
    follow(_lit);
    follow(_held);
    if (_over) _over = now(*_over);
    if (!_over) _leftAt.reset();
}

std::vector<size_t> SuiteDividers::lineOf(size_t bar) const {
    std::vector<size_t> line;
    if (bar >= _bars.size()) return line;
    line.push_back(bar);
    // From one to the next where they touch, give or take the gap between rows.
    constexpr double kTouching = 2.0 * kGap + 1.0;
    for (size_t at = 0; at < line.size(); ++at) {
        const auto [from, to] = reach(_bars[line[at]]);
        for (size_t i = 0; i < _bars.size(); ++i) {
            if (_bars[i].sideBySide != _bars[bar].sideBySide || contains(line, i)) continue;
            if (std::fabs(_bars[i].middle() - _bars[bar].middle()) > kInLine) continue;
            const auto [start, end] = reach(_bars[i]);
            if (std::fabs(start - to) <= kTouching || std::fabs(from - end) <= kTouching) line.push_back(i);
        }
    }
    std::sort(line.begin(), line.end());
    return line;
}

bool SuiteDividers::hover(std::optional<size_t> bar, double now) {
    if (held()) return false;
    if (bar && *bar >= _bars.size()) bar.reset();
    if (!bar) {
        if (_over && !_leftAt) _leftAt = now;
        return false;   // tick() puts the light out
    }
    // On along the same line: the rest goes on too.
    const bool same = _over && contains(lineOf(*_over), *bar);
    _leftAt.reset();
    _over = bar;
    if (same) return tick(now);
    _since = now;
    const bool wasLit = !_lit.empty();
    _lit.clear();
    return wasLit;
}

bool SuiteDividers::tick(double now) {
    if (held() || !_over) return false;
    if (_leftAt) {
        if (now - *_leftAt < kCrossingSeconds) return false;
        _over.reset();
        _leftAt.reset();
        const bool wasLit = !_lit.empty();
        _lit.clear();
        return wasLit;
    }
    if (!_lit.empty() || now - _since < kRestSeconds) return false;
    std::vector<size_t> line = lineOf(*_over);
    if (line.size() < 2) return false;
    _lit = std::move(line);
    return true;
}

void SuiteDividers::take(size_t bar, double position) {
    _held.clear();
    if (bar >= _bars.size()) return;
    if (contains(_lit, bar)) _held = _lit;
    else _held.push_back(bar);
    _grabbed = position - _bars[bar].middle();
}

double SuiteDividers::snapped(double position) const {
    double best = position, nearest = kSnap;
    for (size_t i = 0; i < _bars.size(); ++i) {
        if (_bars[i].sideBySide != _bars[_held.front()].sideBySide || contains(_held, i)) continue;
        const double away = std::fabs(_bars[i].middle() - position);
        if (away > nearest) continue;
        nearest = away;
        best = _bars[i].middle();
    }
    return best;
}

SuiteDividers::Move SuiteDividers::drag(double position) {
    Move out;
    if (!held() || !std::isfinite(position)) return out;
    double to = snapped(position - _grabbed);
    for (const size_t i : _held) {
        if (!_bars[i].inner) continue;
        const Inner& inner = _inner[*_bars[i].inner];
        if (inner.least <= inner.most) to = std::clamp(to, inner.least, inner.most);
    }

    Layout next = _layout;
    // A line stays a line: where one of it can go no further, none does.
    for (int attempt = 0; attempt < 3; ++attempt) {
        next = _layout;
        for (const size_t i : _held) {
            if (_bars[i].inner) continue;
            const Layout::Divider& d = _arrangement.dividers[i];
            next.setRatio(d.split, d.ratioAt(to));
        }
        const Layout::Arrangement then = next.arrange(_width, _height);
        double stopped = to;
        for (const size_t i : _held) {
            if (_bars[i].inner) continue;
            const Layout::Divider& d = then.dividers[i];
            const double at = d.sideBySide ? d.rect.x + d.rect.w / 2.0 : d.rect.y + d.rect.h / 2.0;
            if (std::fabs(at - to) > std::fabs(stopped - to)) stopped = at;
        }
        if (std::fabs(stopped - to) < 1.0) break;
        to = stopped;
    }
    if (!(next == _layout)) out.layout = next;
    for (const size_t i : _held) {
        if (_bars[i].inner) out.inner.emplace_back(_inner[*_bars[i].inner].panel, to);
    }
    return out;
}

std::vector<int> SuiteDividers::heldPanels() const {
    std::vector<int> panels;
    for (const size_t i : _held) {
        if (_bars[i].inner) panels.push_back(_inner[*_bars[i].inner].panel);
    }
    return panels;
}

bool SuiteDividers::letGo() {
    _held.clear();
    _over.reset();
    _leftAt.reset();
    const bool wasLit = !_lit.empty();
    _lit.clear();
    return wasLit;
}

} // namespace kathos::suite
