#pragma once
#include <algorithm>
#include <array>
#include <iterator>
#include <string>
#include <string_view>
#include <vector>

namespace terra_controls {
using Bindings = std::vector<std::vector<int>>;

struct SameContext {
    constexpr bool operator()(int, int) const { return true; }
};

// Move only this input. Replacing the target's primary never silently assigns
// the displaced primary to a different action.
template<typename Same = SameContext>
std::vector<int> assign(Bindings& rows, int selected, int input, Same same = {}) {
    auto& target = rows[selected];
    if (std::find(target.begin(), target.end(), input) != target.end()) return {};
    if (target.empty()) target.push_back(input);
    else target.front() = input;

    std::vector<int> cleared;
    for (int i = 0; i < int(rows.size()); ++i) {
        if (i == selected || !same(selected, i)) continue;
        auto& row = rows[i];
        const auto keep = std::remove(row.begin(), row.end(), input);
        if (keep == row.end()) continue;
        row.erase(keep, row.end());
        cleared.push_back(i);
    }
    return cleared;
}

template<typename Name>
std::string assignment_feedback(std::string input, const Bindings& rows,
                                const std::vector<int>& cleared, Name label) {
    if (cleared.empty()) return {};
    std::string result = "Moved " + input + " from ";
    for (size_t i = 0; i < std::min<size_t>(2, cleared.size()); ++i) {
        if (i) result += ", ";
        const auto row = cleared[i];
        result += label(row);
        if (rows[row].empty()) result += " (now unassigned)";
    }
    if (cleared.size() > 2) result += " and " + std::to_string(cleared.size()-2) + " more";
    return result + ".";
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
    template<typename Action, std::size_t N, typename Same = SameContext>
    bool apply(Bindings &rows, const Action (&actions)[N], bool arcade, Same same = {}) const {
        for (int i = 0; i < count; ++i) {
            if (inputs[i] == fixed_stick) continue;
            const std::string_view binding = key(i, arcade);
            auto action = std::find_if(std::begin(actions), std::end(actions),
                                       [&](const Action &a) { return a.key == binding; });
            if (action == std::end(actions)) return false;
            assign(rows, int(action - actions), inputs[i], same);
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
