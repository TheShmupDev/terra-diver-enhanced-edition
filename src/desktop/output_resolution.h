#pragma once

#include "picture_scale.h"
#include <algorithm>
#include <cstdint>
#include <string_view>
#include <utility>

namespace terra_output {
enum class Resolution { Native, Cap1080p };

inline constexpr Resolution parse(std::string_view value) {
    return value == "1080p" ? Resolution::Cap1080p : Resolution::Native;
}

struct Rect {
    int x, y, w, h;
    constexpr bool operator==(const Rect&) const = default;
};

struct Picture {
    int work_width, work_height;
    Rect work, display;
};

inline std::pair<int, int> canvas(int width, int height, Resolution resolution) {
    constexpr int max_width = 1920, max_height = 1080;
    if (resolution == Resolution::Native || width < 1 || height < 1 ||
        (width <= max_width && height <= max_height)) return {width, height};
    if (int64_t(width) * max_height > int64_t(height) * max_width)
        return {max_width, std::max(1, int(int64_t(height) * max_width / width))};
    return {std::max(1, int(int64_t(width) * max_height / height)), max_height};
}

inline Picture picture(int width, int height, int dots, int lines, bool pal, terra_picture::Mode mode,
                       Resolution resolution) {
    const auto [work_width, work_height] = canvas(width, height, resolution);
    const auto [w, h] = terra_picture::size(work_width, work_height, dots, lines, pal, mode);
    const Rect work{(work_width - w) / 2, (work_height - h) / 2, w, h};
    if (work_width == width && work_height == height) return {width, height, work, work};

    // Integer modes are calculated in the actual work raster. Project both
    // edges to physical pixels without changing the window, output or UI.
    const auto project = [](int edge, int src, int dst) {
        return int((int64_t(edge) * dst + src / 2) / src);
    };
    const int x = project(work.x, work_width, width);
    const int y = project(work.y, work_height, height);
    return {work_width, work_height, work, {x, y,
        project(work.x + work.w, work_width, width) - x,
        project(work.y + work.h, work_height, height) - y}};
}
} // namespace terra_output
