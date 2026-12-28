//
//  CardColumns.cpp
//  kathos-render
//

#include "kathos/render/CardColumns.h"

#include <algorithm>
#include <functional>
#include <limits>

namespace kathos::ui {

std::vector<int> balancedColumns(const std::vector<double>& heights, const std::vector<bool>& last, int columns,
                                 double gap) {
    const size_t n = heights.size();
    std::vector<int> best(n, 0);
    if (n == 0 || columns <= 1) return best;
    if (n > 12) {
        std::vector<double> col(static_cast<size_t>(columns), 0.0);
        for (size_t i = 0; i < n; ++i) {
            const auto at = last[i] ? col.end() - 1 : std::min_element(col.begin(), col.end());
            best[i] = static_cast<int>(at - col.begin());
            *at += heights[i] + gap;
        }
        return best;
    }
    std::vector<int> pick(n, 0);
    std::vector<double> col(static_cast<size_t>(columns), 0.0);
    double bestTallest = std::numeric_limits<double>::infinity();
    // col[c] is the column's height plus a trailing gap once it has a card.
    std::function<void(size_t, double)> place = [&](size_t i, double tallest) {
        if (tallest >= bestTallest) return;
        if (i == n) {
            bestTallest = tallest;
            best = pick;
            return;
        }
        const int first = last[i] ? columns - 1 : 0;
        const int end = last[i] ? columns : (i == 0 ? 1 : columns);
        for (int c = first; c < end; ++c) {
            const double before = col[static_cast<size_t>(c)];
            col[static_cast<size_t>(c)] = before + heights[i] + gap;
            pick[i] = c;
            place(i + 1, std::max(tallest, before + heights[i]));
            col[static_cast<size_t>(c)] = before;
        }
    };
    place(0, 0.0);
    return best;
}

} // namespace kathos::ui
