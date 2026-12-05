#pragma once
#include <string_view>

namespace terra_speed_setting {
inline constexpr char key[] = "prevent_arcade_slowdown";
inline constexpr char label[] = "Prevent arcade slowdown";

// Preserve a single old choice; if two saved choices conflict, use original timing.
inline constexpr bool from_settings(std::string_view shared, std::string_view original, std::string_view enhanced) {
    if (shared == "true") return true;
    if (shared == "false") return false;
    if (original == "false" || enhanced == "false") return false;
    return original == "true" || enhanced == "true";
}
} // namespace terra_speed_setting


namespace terra_timing {
// Only the combat dispatcher uses this option. Device waits and vertical
// blanking still advance at the edition's normal rate.
inline bool no_slowdown = false;
}
