#pragma once

#include "next_extend_location.h"
#include <cstdint>

namespace terra_fps {
using Position = terra_extend::Position;
inline constexpr char key[] = "fps_position";
inline constexpr auto& values = terra_extend::position_values;
inline constexpr auto& names = terra_extend::position_names;

inline constexpr Position configured(std::string_view value) {
    for (int i = 0; i < 4; ++i)
        if (value == values[i]) return Position(i);
    return Position::Off;
}

// Keep existing Rank/Extend precedence. A conflicting imported FPS slot
// is hidden, not relocated or rewritten.
inline constexpr bool occupied(Position position, terra_rank::Display rank, terra_rank::Location at, Position extend) {
    return position != Position::Off &&
        (terra_extend::slot_blocked(position, rank, at) || position == terra_extend::effective_position(extend, rank, at));
}
inline constexpr Position visible(Position position, terra_rank::Display rank, terra_rank::Location at, Position extend) {
    return occupied(position, rank, at, extend) ? Position::Off : position;
}

struct Sample {
    uint64_t start{}, last{};
    uint32_t first{}, previous{};
    unsigned rate{};
    bool ready{};
    void reset() { *this = {}; }
    void observe(bool active, uint32_t update, uint64_t ns) {
        if (!active || !update) { reset(); return; }
        if (!previous || update < previous || ns < last || ns - last > 3'000'000'000u) {
            *this = {ns, ns, update, update, 0, false};
            return;
        }
        last = ns;
        previous = update;
        const auto elapsed = ns - start;
        if (elapsed >= 1'000'000'000u) {
            rate = unsigned((uint64_t(update - first) * 1'000'000'000u + elapsed / 2) / elapsed);
            ready = true;
            start = ns;
            first = update;
        }
    }
};
} // namespace terra_fps
