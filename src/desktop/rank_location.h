#pragma once

#include <string_view>

namespace terra_rank {
enum class Display { Off, Number, Graph, Both };
inline constexpr Display default_display = Display::Both;
inline constexpr const char* displays[] = {"off", "number", "graph", "both"};
inline constexpr const char* display_names[] = {"Off", "Number", "Graph", "Both"};

inline constexpr Display display_from_setting(std::string_view value) {
    for (int i = 0; i < 4; ++i)
        if (value == displays[i]) return Display(i);
    return default_display;
}

enum Location { BottomLeft, BottomRight, TopCenter };
inline constexpr const char* locations[] = {"bottom-left", "bottom-right", "top-center"};
inline constexpr const char* location_names[] = {"Bottom left", "Bottom right", "Top center"};

inline constexpr Location from_setting(std::string_view value) {
    if (value == locations[BottomRight]) return BottomRight;
    if (value == locations[TopCenter]) return TopCenter;
    return BottomLeft;
}
} // namespace terra_rank
