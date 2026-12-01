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

constexpr unsigned dots_since_hsync(uint64_t elapsed_ns, unsigned line_dots) {
    return unsigned(elapsed_ns * 9 * line_dots / 572000);
}
} // namespace ntsc_raster
