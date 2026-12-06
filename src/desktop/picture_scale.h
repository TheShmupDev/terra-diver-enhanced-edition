#pragma once

#include <algorithm>
#include <string_view>
#include <utility>

namespace terra_picture {
enum Mode { Fit, Integer4x3, SquarePixels, SquarePixelsFit };
inline constexpr const char* names[] = {"4:3 Fit", "4:3 Integer", "Square Pixels", "Square Pixels (Fit)"};
inline constexpr const char* values[] = {"tv", "integer-4x3", "integer", "square-fit"};
inline constexpr int mode_count = sizeof(names) / sizeof(names[0]);

inline Mode from_setting(std::string_view value) {
    if (value == values[Integer4x3]) return Integer4x3;
    if (value == values[SquarePixels]) return SquarePixels;
    if (value == values[SquarePixelsFit]) return SquarePixelsFit;
    return Fit;
}

inline std::pair<int, int> size(int width, int height, int dots, int lines, bool pal, Mode mode) {
    // Fit the full TV frame first. PAL blanking occupies part of that frame.
    const int tv_lines = pal ? std::max(lines, lines > 256 ? 512 : 256) : lines;
    if (mode == SquarePixelsFit && dots > 0 && lines > 0 && width > 0 && height > 0) {
        // Fill the limiting axis at a common fractional scale. Round
        // only the other dimension to the nearest drawable pixel so the
        // CRT output never needs a second fractional resampling pass.
        const int active_limit = std::max(1, int(1LL * height * lines / tv_lines));
        if (1LL * width * lines <= 1LL * active_limit * dots)
            return {width, std::max(1, int((1LL * width * lines + dots / 2) / dots))};
        return {std::max(1, int((1LL * active_limit * dots + lines / 2) / lines)), active_limit};
    }
    int w = width, h = width * 3 / 4;
    if (h > height) { h = height; w = height * 4 / 3; }

    if (mode == Integer4x3) {
        int scale = h / tv_lines;
        if (scale > 0) {
            h = tv_lines * scale;
            w = (h * 4 + 1) / 3; // Nearest display column to the 4:3 width.
        }
    } else if (mode == SquarePixels) {
        // Preserve the original integer mode's interlaced and high-dot grids.
        int base_w = dots * (dots <= 352 && lines > 256 ? 2 : 1);
        int base_h = tv_lines * (dots > 352 && lines <= 256 ? 2 : 1);
        int scale = std::min(width / base_w, height / base_h);
        if (scale > 0) { w = base_w * scale; h = base_h * scale; }
        else {
            w = width;
            h = w * base_h / base_w;
            if (h > height) { h = height; w = h * base_w / base_h; }
        }
    }
    return {w, h * lines / tv_lines};
}
} // namespace terra_picture
