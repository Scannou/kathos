//
//  CardColumns.h
//  kathos-render
//
//  How the settings pages arrange their cards. Plain C++.
//

#pragma once

#include <vector>

namespace kathos::ui {

// The column of each card (`heights` in form order) that makes the tallest
// column as short as possible, with `gap` between cards in a column. Every
// arrangement is tried: the cards keep their form order within a column,
// the first one stays top left and those marked in `last` go in the last
// column; of equally good ones the first found (earlier cards in earlier
// columns) wins. Beyond a dozen cards, each simply goes into the shortest
// column.
std::vector<int> balancedColumns(const std::vector<double>& heights, const std::vector<bool>& last, int columns,
                                 double gap);

} // namespace kathos::ui
