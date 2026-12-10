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
    if (!valid_mode(mode) || width < 1 || height < 1) return {width, height};
    // A real display mode defines its own work aspect (especially 4:3 CRT modes).
    // Use its exact raster when it fits; scale down uniformly for smaller windows.
    if (mode.width <= width && mode.height <= height) return {mode.width, mode.height};
    if (int64_t(width) * mode.height < int64_t(height) * mode.width)
        return {width, std::max(1, int(int64_t(mode.height) * width / mode.width))};
    return {std::max(1, int(int64_t(mode.width) * height / mode.height)), height};
}

inline Picture picture(int width, int height, int dots, int lines, bool pal, terra_picture::Mode mode,
                       ModeSize mode_size) {
    const auto [work_width, work_height] = canvas(width, height, mode_size);
    const auto [w, h] = terra_picture::size(work_width, work_height, dots, lines, pal, mode);
    const Rect work{(work_width - w) / 2, (work_height - h) / 2, w, h};
    if (work_width == width && work_height == height) return {width, height, work, work};

    // Use one scale for both axes: a 4:3 mode on a 16:9 display remains 4:3.
    // Center the entire virtual surface, then project the picture's integer edges.
    const bool use_width = int64_t(width) * work_height < int64_t(height) * work_width;
    const int physical = use_width ? width : height, virtual_size = use_width ? work_width : work_height;
    const auto scale = [physical, virtual_size](int edge) {
        return int((int64_t(edge) * physical + virtual_size / 2) / virtual_size);
    };
    const int inset_x = (width - scale(work_width)) / 2, inset_y = (height - scale(work_height)) / 2;
    return {work_width, work_height, work, {inset_x + scale(work.x), inset_y + scale(work.y),
        scale(work.x + work.w) - scale(work.x), scale(work.y + work.h) - scale(work.y)}};
}
// Legacy pure geometry API for existing fixtures. Runtime now uses exact advertised ModeSize.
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
    const auto scale = [](int edge, int src, int dst) { return int((int64_t(edge) * dst + src / 2) / src); };
    const int x = scale(work.x, work_width, width), y = scale(work.y, work_height, height);
    return {work_width, work_height, work, {x,y,scale(work.x+work.w,work_width,width)-x,
                                           scale(work.y+work.h,work_height,height)-y}};
}
} // namespace terra_output
