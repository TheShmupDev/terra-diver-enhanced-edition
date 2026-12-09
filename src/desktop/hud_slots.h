#pragma once

#include "next_extend_location.h"
#include <algorithm>

namespace terra_hud {
// Native HUD tile coordinates, before 4:3/aspect projection. The stock score
// and HI-SCORE occupy the first two rows; the credits occupy the bottom band.
inline constexpr int top_safe_row = 24;
inline constexpr int extend_bottom_reserve = 32;
inline constexpr int side_margin(int width) { return std::max(4, (width - 304) / 2); }

struct Point { int x, y; };
inline constexpr Point extend_origin(terra_extend::Position position, int width, int height, int text_width) {
    using terra_extend::Position;
    if (position == Position::TopCenter) return {(width - text_width) / 2, top_safe_row};
    const int margin = side_margin(width);
    return {position == Position::BottomRight ? width - margin - text_width : margin,
            height - extend_bottom_reserve};
}
}
