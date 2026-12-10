#pragma once

#include <string_view>

namespace terra_rank {
enum class Units { Absolute, Percentage };
inline constexpr Units default_units = Units::Absolute;
inline constexpr const char* units_key = "rank_units";
inline constexpr const char* units_values[] = {"absolute", "percentage"};
inline constexpr const char* units_names[] = {"Absolute", "Percentage"};
inline constexpr const char* units_help = "Percentage of rank scale, not difficulty.";

inline constexpr Units units_from_setting(std::string_view value) {
    if (value == units_values[int(Units::Percentage)]) return Units::Percentage;
    if (value == units_values[int(Units::Absolute)]) return Units::Absolute;
    return default_units;
}

inline constexpr unsigned displayed_rank(unsigned raw, Units units) {
    return units == Units::Percentage ? (raw * 100 + 127) / 255 : raw;
}

enum class Display { Off, Number, Graph, Both };
inline constexpr Display default_display = Display::Both;
inline constexpr const char* displays[] = {"off", "number", "graph", "both"};
inline constexpr const char* display_names[] = {"Off", "Number", "Graph", "Both"};

inline constexpr Display display_from_setting(std::string_view value) {
    for (int i = 0; i < 4; ++i)
        if (value == displays[i]) return Display(i);
    return default_display;
}

enum Location { BottomLeft, BottomRight, TopCenter, BottomCenter, TopRight };
inline constexpr const char* locations[] = {"bottom-left", "bottom-right", "top-center", "bottom-center", "top-right"};
inline constexpr const char* location_names[] = {"Bottom left", "Bottom right", "Top center", "Bottom center", "Top right"};

inline constexpr Location from_setting(std::string_view value) {
    for (unsigned i = 0; i < sizeof locations / sizeof locations[0]; ++i)
        if (value == locations[i]) return Location(i);
    return BottomLeft;
}
} // namespace terra_rank
