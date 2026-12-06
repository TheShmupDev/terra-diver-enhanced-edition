#pragma once

#include <string_view>

namespace terra_oubu {
inline constexpr char key[] = "enable_oubu";
// ImGui expects UTF-8 even when a Windows compiler uses a legacy source code page.
// The in-game bitmap font only supports the ASCII spelling.
inline constexpr char label[] = "Enable Obu";
inline constexpr char launcher_label[] = "Enable \xC5\x8C" "bu";
inline constexpr char heading[] = "Fourth ship (\xC5\x8C" "bu)";
inline constexpr char install_label[] = "Install \xC5\x8C" "bu\xE2\x80\xA6";
inline constexpr char include_label[] = "Include PS1 fourth ship (\xC5\x8C" "bu, 232 MiB)";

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
