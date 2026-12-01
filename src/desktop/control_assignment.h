#pragma once
#include <algorithm>
#include <vector>

namespace terra_controls {
using Bindings = std::vector<std::vector<int>>;

// Move an input to the selected action. A displaced action takes the old primary
// input when possible. Keep unrelated alternate bindings in their original order.
inline void assign(Bindings& rows, int selected, int input) {
    auto& target = rows[selected];
    const auto current = std::find(target.begin(), target.end(), input);
    const int displaced = current == target.end() && !target.empty() ? target.front() : -1;
    if (current != target.end())
        std::iter_swap(target.begin(), current);
    else if (target.empty())
        target.push_back(input);
    else
        target.front() = input;

    bool swapped = false;
    for (auto& row : rows) {
        if (&row == &target) continue;
        auto found = std::find(row.begin(), row.end(), input);
        if (found == row.end()) continue;
        if (!swapped && displaced >= 0) {
            if (std::find(row.begin(), row.end(), displaced) == row.end())
                *found = displaced;
            swapped = true;
        }
        row.erase(std::remove(row.begin(), row.end(), input), row.end());
    }
}
}
