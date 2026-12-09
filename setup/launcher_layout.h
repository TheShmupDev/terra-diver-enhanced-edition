#pragma once

#include <algorithm>
#include <cmath>

namespace setup::launcher_layout {
constexpr int preferred_width = 840, preferred_height = 660;
constexpr int min_width = 560, min_height = 470;

struct Layout {
    float scale;
    int width, height, minimum_width, minimum_height;
};

// Work area is in Windows pixels and already excludes the taskbar. Reserve
// extra space for the title bar, frame and a little breathing room.
inline Layout fit(float dpi, int work_width, int work_height) {
    const float requested = std::isfinite(dpi) && dpi > 0 ? dpi : 1.f;
    const int width = std::max(1, work_width - int(std::ceil(24 * requested)));
    const int height = std::max(1, work_height - int(std::ceil(48 * requested)));
    const float scale = std::min({requested, float(width) / min_width, float(height) / min_height});
    auto size = [scale](int logical, int available) {
        return std::clamp(int(std::ceil(logical * scale)), 1, available);
    };
    return {scale, size(preferred_width, width), size(preferred_height, height),
                   size(min_width, width), size(min_height, height)};
}
}
