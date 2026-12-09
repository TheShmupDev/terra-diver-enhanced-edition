#pragma once
#include <string_view>

namespace terra_difficulty {
// The original game's Normal level does not change. The Saturn app defaults
// to the level paired with Arcade on the standard leaderboard.
inline constexpr unsigned native_normal = 4, count = 8;
inline constexpr unsigned application_default(bool arcade) { return arcade ? native_normal : 5u; }
inline constexpr const char* key(bool arcade) { return arcade ? "arcade_difficulty" : "saturn_difficulty"; }
// A missing/invalid level or the historical value 0 is not an explicit choice.
inline constexpr unsigned parse(std::string_view text) {
    return text.size() == 1 && text[0] >= '1' && text[0] <= '8' ? unsigned(text[0] - '0') : 0;
}
inline constexpr unsigned configured(std::string_view text, bool arcade) {
    const auto level = parse(text);
    return level ? level : application_default(arcade);
}
inline constexpr const char* compact_names[] = {"1", "2", "3", "4", "5", "6", "7", "8"};
inline constexpr const char* names[] = {
    "1", "2", "3", "4 (Normal)", "5", "6", "7", "8"
};
}
