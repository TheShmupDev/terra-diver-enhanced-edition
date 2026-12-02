#pragma once
#include <algorithm>
#include <array>
#include <iterator>
#include <string>
#include <string_view>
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

// Both controls panels use the same prompts. Rapid fire uses a different guest
// button on the Saturn and arcade editions.
struct QuickSetup {
    struct Step { const char *name, *key; };
    static constexpr Step steps[] = {
        {"Up", "up"}, {"Down", "down"}, {"Left", "left"}, {"Right", "right"},
        {"Shot", "a"}, {"Bomb", "b"}, {"Radar switch", "c"}, {"Rapid fire", nullptr}, {"Start", "start"}
    };
    static constexpr int count = int(std::size(steps));
    static constexpr int fixed_stick = -1;
    std::array<int, count> inputs{};
    int step = -1;
    bool gamepad = false;

    bool active() const { return step >= 0; }
    void begin() { step = 0; }
    void cancel() { step = -1; }
    bool accepts(bool pad) const { return step == 0 || gamepad == pad; }
    bool matches_stick(int dx, int dy) const {
        return (step == 0 && dy < 0) || (step == 1 && dy > 0) ||
               (step == 2 && dx < 0) || (step == 3 && dx > 0);
    }
    std::string prompt() const {
        return std::to_string(step + 1) + " of " + std::to_string(count) + "   " + steps[step].name;
    }
    const char *key(int i, bool arcade) const {
        return steps[i].key ? steps[i].key : arcade ? "z" : "l";
    }
    template<typename Action, std::size_t N>
    bool apply(Bindings &rows, const Action (&actions)[N], bool arcade) const {
        for (int i = 0; i < count; ++i) {
            if (inputs[i] == fixed_stick) continue;
            const std::string_view binding = key(i, arcade);
            auto action = std::find_if(std::begin(actions), std::end(actions),
                                       [&](const Action &a) { return a.key == binding; });
            if (action == std::end(actions)) return false;
            assign(rows, int(action - actions), inputs[i]);
        }
        return true;
    }
    // Leave the cursor on Start until the settings write succeeds so it can be retried.
    bool capture(int input, bool pad, std::string &message) {
        if (!accepts(pad)) return false;
        auto end = inputs.begin() + step;
        auto prior = std::find(inputs.begin(), end, input);
        if (input != fixed_stick && prior != end) {
            message = std::string("Already used for ") + steps[prior - inputs.begin()].name + ". Try another.";
            return false;
        }
        message.clear();
        gamepad = pad;
        inputs[step] = input;
        if (step == count - 1) return true;
        ++step;
        return false;
    }
};
}
