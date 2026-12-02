#pragma once
#include "../src/desktop/menu_style.h"
#include <string>

namespace setup {
inline const auto muted = terra_menu::color(pause_theme::muted), accent = terra_menu::color(pause_theme::gold);
inline const ImVec4 error_color{1, .71f, .59f, 1};
void body_text(const std::string &text, ImVec4 color = terra_menu::color(pause_theme::ink));
bool button(const char *text, bool primary = false, ImVec2 size = {0, 40});
} // namespace setup
