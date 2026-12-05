#pragma once

#include <string_view>

namespace terra_oubu {
inline constexpr char key[] = "enable_oubu";
inline constexpr char label[] = "Enable Ōbu";

// Fresh profiles keep the original three pilots. An explicit old opt-out
// wins if different editions used conflicting choices.
inline constexpr bool from_settings(std::string_view shared, std::string_view saturn,
                                    std::string_view arcade, std::string_view enhanced) {
    if (shared == "true") return true;
    if (shared == "false") return false;
    if (saturn == "false" || arcade == "false" || enhanced == "false") return false;
    return saturn == "true" || arcade == "true" || enhanced == "true";
}
} // namespace terra_oubu
