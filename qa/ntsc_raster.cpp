// Check the NTSC scanline scheduler over a full credit and across legacy saves.
#include "../src/ntsc_raster.h"
#include <cstdio>
#include <initializer_list>

int main() {
    ntsc_raster::Clock clock;
    const uint64_t last_line = 145000u * 263u;
    for (uint64_t line = 0; line <= last_line; ++line) {
        const auto begin = clock.line_time(line);
        const auto next = clock.line_time(line + 1);
        if (clock.line_number(begin) != line || clock.line_number(next - 1) != line ||
            next - begin < 63555 || next - begin > 63556) return 1;
    }
    ntsc_raster::BlankingDeadline<263> deadline;
    ntsc_raster::BlankingDeadline<263, 255> field_deadline;
    ntsc_raster::BlankingDeadline<263, 255, 262> page_deadline;
    for (uint64_t origin : {0u, 250000u, 0u}) {
        clock.origin_ns = origin;
        for (int field : {0, 1, 3, 2, 0}) {
            for (unsigned line = 0; line < 263; ++line) {
                const uint64_t absolute = field * 263u + line;
                const auto expected = clock.line_time(absolute + (line ? 263 - line : 1));
                if (deadline.at(clock, clock.line_time(absolute)) != expected ||
                    deadline.at(clock, clock.line_time(absolute + 1) - 1) != expected) return 1;
                const auto field_end = line && line < 255 ? clock.line_time(field * 263u + 255) : expected;
                if (field_deadline.at(clock, clock.line_time(absolute)) != field_end ||
                    field_deadline.at(clock, clock.line_time(absolute + 1) - 1) != field_end) return 1;
                const auto page_end = line >= 255 && line < 262 ? clock.line_time(field * 263u + 262) : field_end;
                if (page_deadline.at(clock, clock.line_time(absolute)) != page_end ||
                    page_deadline.at(clock, clock.line_time(absolute + 1) - 1) != page_end) return 1;
            }
        }
        if (deadline.at(clock, 0) != clock.line_time(1)) return 1;
    }
    for (const uint16_t mode : {0, 1, 2, 3}) {
        const unsigned dots = ntsc_raster::line_dots(mode);
        const unsigned width = (mode & 1) ? 352 : 320;
        const uint64_t first_pixel = (80 * 572000 + 9 * dots - 1) / (9 * dots);
        if (ntsc_raster::dots_since_hsync(first_pixel - 1, dots) != 79 ||
            ntsc_raster::dots_since_hsync(first_pixel, dots) != 80) return 1;
        const auto border = ntsc_raster::right_border_ns(mode);
        if (ntsc_raster::dots_since_hsync(border - 1, dots) != 80 + width - 1 ||
            ntsc_raster::dots_since_hsync(border, dots) != 80 + width) return 1;
        for (unsigned dot = 0; dot < dots; ++dot) {
            const bool visible = dot >= 80 && dot < 80 + width;
            if (ntsc_raster::horizontal_blank(dot, mode) == visible) return 1;
        }
    }
    clock.restore_rounded_clock(last_line);
    const auto old_boundary = last_line * 63556;
    if (clock.elapsed_in_line(0) || clock.line_time(last_line) != old_boundary ||
        clock.line_number(old_boundary + 35000) != last_line ||
        clock.elapsed_in_line(old_boundary + 35000) != 35000) return 1;
    std::puts("NTSC line boundaries, visible dot timing and legacy save phase matched.");
}
