#pragma once

#include <algorithm>
#include <cstdint>
#include <utility>

namespace terra_crt {

struct Quality {
    int mode;
    int divisor;
    bool operator==(const Quality& other) const { return mode == other.mode && divisor == other.divisor; }
    bool operator!=(const Quality& other) const { return !(*this == other); }
};

inline std::pair<int, int> reduced_size(int w, int h, int dots, int lines, int divisor) {
    // At least three output rows per original scanline when there is room.
    // Maintain the picture's aspect ratio before scaling to the real viewport.
    const int reduced_h = std::min(h, std::max({(h + divisor - 1) / divisor, lines * 3, (dots * h + w - 1) / w}));
    return {std::max(1, (w * reduced_h + h / 2) / h), reduced_h};
}

// SDL's software backend performs texture copies during presentation. On GPU
// backends present can block on the display or driver, not the CPU filter.
inline constexpr bool account_present(bool software, bool synchronized) {
    return software && !synchronized;
}

// Software CRT effects must leave time for simulation, input and audio. An
// isolated stall or the first lookup-table build does not change the effect.
class FrameBudget {
public:
    void reset() { *this = {}; }

    Quality level(int requested, int width, int height, int dots, int lines) {
        if (requested != requested_ || width != width_ || height != height_ ||
            dots != dots_ || lines != lines_) {
            requested_ = requested;
            effective_ = {requested, 1};
            width_ = width;
            height_ = height;
            dots_ = dots;
            lines_ = lines;
            pressure_ = 0;
            warm_ = false;
        }
        return effective_;
    }

    Quality record(std::uint64_t render_ns, std::uint64_t field_ns) {
        if (!effective_.mode || !field_ns) return effective_;
        if (!warm_) {
            warm_ = true;
            return effective_;
        }
        // Leave roughly 38% of the field for emulation, texture upload,
        // presentation and the other work not counted by the filter timer.
        const auto budget = field_ns * 5 / 8;
        if (render_ns > budget)
            pressure_ += render_ns > field_ns * 2 ? 4 : 2;
        else
            pressure_ = std::max(0, pressure_ - 1);
        if (pressure_ >= 8) {
            const int next = effective_.divisor + 1;
            if (next <= 3 &&
                reduced_size(width_, height_, dots_, lines_, next) !=
                (effective_.divisor == 1 ? std::pair{width_, height_} :
                    reduced_size(width_, height_, dots_, lines_, effective_.divisor)))
                effective_.divisor = next;
            else if (effective_.mode == 2) effective_.mode = 1;
            else effective_ = {0, 1};
            pressure_ = 0;
            warm_ = false;
        }
        return effective_;
    }

private:
    Quality effective_{0, 1};
    int requested_ = 0, width_ = 0, height_ = 0, dots_ = 0, lines_ = 0, pressure_ = 0;
    bool warm_ = false;
};

} // namespace terra_crt
