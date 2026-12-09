#pragma once
#include <string_view>

namespace terra_hitboxes {
enum class Style { Wireframe, ThickOutline, Filled };
inline constexpr Style default_style = Style::Wireframe;
inline constexpr const char* style_key = "hitboxes_style";
inline constexpr const char* style_values[] = {"wireframe", "thick-outline", "filled"};
inline constexpr const char* style_names[] = {"Wireframe", "Thick outline", "Filled"};

inline constexpr Style style_from_setting(std::string_view value) {
    if (value == style_values[1]) return Style::ThickOutline;
    if (value == style_values[2]) return Style::Filled;
    return default_style;
}
} // namespace terra_hitboxes
