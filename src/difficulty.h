#pragma once
#include <string_view>

namespace terra_difficulty {
// Zero means use the original game configuration rather than overriding it.
inline constexpr unsigned normal = 4, count = 8;
inline constexpr const char* key(bool arcade) { return arcade ? "arcade_difficulty" : "saturn_difficulty"; }
inline constexpr unsigned parse(std::string_view text) {
    return text.size() == 1 && text[0] >= '1' && text[0] <= '8' ? unsigned(text[0] - '0') : 0;
}
inline constexpr const char* compact_names[] = {"1", "2", "3", "4", "5", "6", "7", "8"};
inline constexpr const char* names[] = {
    "1", "2", "3", "4 (Normal)", "5", "6", "7", "8"
};
}
