#pragma once
#include "imgui.h"
#include <string>

namespace setup {
inline const ImVec4 muted{0.68f, 0.75f, 0.80f, 1}, mint{0.50f, 0.93f, 0.77f, 1},
    error_color{1, 0.70f, 0.56f, 1};
void body_text(const std::string &text, ImVec4 color = ImVec4(0.90f, 0.93f, 0.95f, 1));
void title(const char *text);
void label(const char *text);
bool button(const char *text, bool primary = false);
} // namespace setup
