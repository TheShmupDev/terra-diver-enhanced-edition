#pragma once
#include <string_view>

namespace terra_speed_setting {
inline constexpr char key[] = "prevent_arcade_slowdown";
inline constexpr char label[] = "Slowdown";
inline constexpr char label_ja[] = "処理落ち";
inline constexpr const char* names[] = {"Original", "None"};
inline constexpr const char* names_ja[] = {"オリジナル", "なし"};
inline constexpr char help[] = "Original keeps the game's slowdown. None removes it during combat.";
inline constexpr char help_ja[] = "「なし」にすると、戦闘中の処理落ちがなくなります。";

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
