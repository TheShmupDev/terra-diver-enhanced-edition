#pragma once

#include <cstdint>

namespace ntsc_raster {
// 1708 SH-2 clocks at master/65 and 1820 at master/61 both span 111020
// master clocks. At the NTSC crystal frequency that is 572000/9 ns per line.
constexpr uint64_t start(uint64_t line) {
    return (line / 9) * 572000 + ((line % 9) * 572000 + 8) / 9;
}

constexpr uint64_t line_at(uint64_t ns) {
    return (ns / 572000) * 9 + (ns % 572000) * 9 / 572000;
}

// Preserve the beam position when reading a state that counted 63556 ns per line.
struct Clock {
    uint64_t origin_ns = 0;

    uint64_t line_time(uint64_t line) const { return origin_ns + start(line); }
    uint64_t line_number(uint64_t ns) const {
        return ns < origin_ns ? 0 : line_at(ns - origin_ns);
    }
    uint64_t elapsed_in_line(uint64_t ns) const {
        return ns < origin_ns ? 0 : ns - line_time(line_number(ns));
    }
    void restore_rounded_clock(uint64_t line) { origin_ns = line * 63556 - start(line); }
};

// Both the video hardware and the master CPU scheduler use this beam origin.
inline Clock video_clock;

// Cache the next device boundary. The host field boundary and the falling
// edge of VBlank can both occur before the counter wraps to row zero.
template<unsigned Lines, unsigned FieldEnd = 0, unsigned BlankOut = 0>
struct BlankingDeadline {
    static_assert(FieldEnd < Lines && BlankOut < Lines && (!BlankOut || BlankOut > FieldEnd));
    uint64_t origin = 0, first = 0, next = 0;

    uint64_t at(const Clock& clock, uint64_t now) {
        if (clock.origin_ns == origin && now >= first && now < next) return next;
        auto line = clock.line_number(now) + 1;
        const auto position = line % Lines;
        if (position > 1) {
            const unsigned boundary = position <= FieldEnd ? FieldEnd : position <= BlankOut ? BlankOut : Lines;
            line += boundary - position;
        }
        origin = clock.origin_ns;
        first = now;
        next = clock.line_time(line);
        return next;
    }
};

constexpr unsigned dots_since_hsync(uint64_t elapsed_ns, unsigned line_dots) {
    return unsigned(elapsed_ns * 9 * line_dots / 572000);
}

constexpr unsigned line_dots(uint16_t tvmd) { return (tvmd & 1) ? 455 : 427; }

constexpr unsigned right_border_dot(uint16_t tvmd) {
    return 80 + ((tvmd & 1) ? 352u : 320u);
}

// First nanosecond in the right border, measured from the preceding HSYNC.
constexpr uint64_t right_border_ns(uint16_t tvmd) {
    const unsigned divisor = 9 * line_dots(tvmd);
    return (uint64_t(right_border_dot(tvmd)) * 572000 + divisor - 1) / divisor;
}

// VCounter advances at HSYNC. HBlank spans the right border of the old
// line and the first 80 dots of the new one in both horizontal modes.
constexpr bool horizontal_blank(unsigned dot, uint16_t tvmd) {
    return dot < 80 || dot >= right_border_dot(tvmd);
}
} // namespace ntsc_raster
