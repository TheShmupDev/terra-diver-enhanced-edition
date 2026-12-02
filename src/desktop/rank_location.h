#pragma once

#include <string_view>

namespace terra_rank {
enum Location { BottomLeft, BottomRight, TopCenter };
inline constexpr const char* locations[] = {"bottom-left", "bottom-right", "top-center"};
inline constexpr const char* location_names[] = {"Bottom left", "Bottom right", "Top center"};

inline Location from_setting(std::string_view value) {
    if (value == locations[BottomRight]) return BottomRight;
    if (value == locations[TopCenter]) return TopCenter;
    return BottomLeft;
}
} // namespace terra_rank
