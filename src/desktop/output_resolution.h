#pragma once

#include "picture_scale.h"
#include <algorithm>
#include <cstdint>
#include <charconv>
#include <string>
#include <vector>
#include <string_view>
#include <utility>

namespace terra_output {
enum class Resolution { Native, Cap1080p };

inline constexpr Resolution parse(std::string_view value) {
    return value == "1080p" ? Resolution::Cap1080p : Resolution::Native;
}

struct ModeSize {
    int width = 0, height = 0;
    constexpr bool operator==(ModeSize other) const {
        return width == other.width && height == other.height;
    }
    constexpr bool operator!=(ModeSize other) const { return !(*this == other); }
};
inline constexpr ModeSize native_mode{}, full_hd{1920, 1080};
inline constexpr bool valid_mode(ModeSize mode) { return mode.width > 0 && mode.height > 0; }

inline ModeSize parse_mode(std::string_view stored) {
    if (stored == "1080p") return full_hd;
    const auto x = stored.find('x');
    if (x == stored.npos || x == 0 || x + 1 == stored.size()) return native_mode;
    ModeSize size;
    const auto* first = stored.data();
    const auto* end = first + stored.size();
    const auto [a, ae] = std::from_chars(first, first + x, size.width);
    const auto [b, be] = std::from_chars(first + x + 1, end, size.height);
    return ae == std::errc{} && be == std::errc{} && a == first + x && b == end
           && valid_mode(size) ? size : native_mode;
}

inline std::string label(ModeSize mode) {
    return valid_mode(mode) ? std::to_string(mode.width) + "x" + std::to_string(mode.height) : "Native";
}

inline std::vector<ModeSize> distinct_modes(std::vector<ModeSize> sizes) {
    sizes.erase(std::remove_if(sizes.begin(), sizes.end(), [](ModeSize m) { return !valid_mode(m); }), sizes.end());
    std::sort(sizes.begin(), sizes.end(), [](ModeSize a, ModeSize b) {
        const auto area_a = int64_t(a.width) * a.height, area_b = int64_t(b.width) * b.height;
        if (area_a != area_b) return area_a > area_b;
        return a.width != b.width ? a.width > b.width : a.height > b.height;
    });
    sizes.erase(std::unique(sizes.begin(), sizes.end()), sizes.end());
    return sizes;
}

struct Rect {
    int x, y, w, h;
    constexpr bool operator==(Rect other) const {
        return x == other.x && y == other.y && w == other.w && h == other.h;
    }
};

struct Picture {
    int work_width, work_height;
    Rect work, display;
};

inline std::pair<int, int> canvas(int width, int height, ModeSize mode) {
    const auto [max_width, max_height] = mode;
    if (!valid_mode(mode) || width < 1 || height < 1 ||
        (width <= max_width && height <= max_height)) return {width, height};
    if (int64_t(width) * max_height > int64_t(height) * max_width)
        return {max_width, std::max(1, int(int64_t(height) * max_width / width))};
    return {std::max(1, int(int64_t(width) * max_height / height)), max_height};
}

inline Picture picture(int width, int height, int dots, int lines, bool pal, terra_picture::Mode mode,
                       ModeSize mode_size) {
    const auto [work_width, work_height] = canvas(width, height, mode_size);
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
inline std::pair<int, int> canvas(int width, int height, Resolution resolution) {
    return canvas(width, height, resolution == Resolution::Native ? native_mode : full_hd);
}
inline Picture picture(int width, int height, int dots, int lines, bool pal, terra_picture::Mode mode,
                       Resolution resolution) {
    return picture(width, height, dots, lines, pal, mode, resolution == Resolution::Native ? native_mode : full_hd);
}
} // namespace terra_output
