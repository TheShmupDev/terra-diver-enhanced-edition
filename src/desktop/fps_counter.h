#pragma once

#include "next_extend_location.h"
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <utility>

namespace terra_fps {
using Position = terra_extend::Position;
inline constexpr char key[] = "fps_position";
inline constexpr auto& values = terra_extend::position_values;
inline constexpr auto& names = terra_extend::position_names;

inline constexpr Position configured(std::string_view value) {
    return terra_extend::configured(value);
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

// Keep the first missed pacing deadline visible even if that field skips presentation.
struct DeadlineWarning {
    bool pending{};
    using Time = std::chrono::steady_clock::time_point;
    void observe(bool active, Time due, Time now) {
        pending = active && (pending || now > due);
    }
    bool take() { return std::exchange(pending, false); }
};

struct Sample {
    uint64_t last_sample_ns{}, last_update_ns{};
    uint32_t last_update{};
    unsigned rate{};
    DeadlineWarning warning;
    bool ready{};
    void reset() { *this = {}; }
    void observe(bool active, uint32_t update, uint64_t ns) {
        if (!active || !update) { reset(); return; }
        if (!last_update || update < last_update || ns < last_sample_ns ||
            ns - last_sample_ns > 3'000'000'000ull) {
            reset();
            last_update = update;
            last_update_ns = last_sample_ns = ns;
            return;
        }
        last_sample_ns = ns;
        const auto elapsed = ns - last_update_ns;
        if (!elapsed) return;
        if (update != last_update) {
            rate = unsigned((uint64_t(update - last_update) * 1'000'000'000ull + elapsed / 2) / elapsed);
            ready = true;
            last_update_ns = ns;
            last_update = update;
        } else if (ready) {
            // A late update already bounds the live rate while we wait for it.
            rate = std::min(rate, unsigned((1'000'000'000ull + elapsed / 2) / elapsed));
        }
    }
};
} // namespace terra_fps
