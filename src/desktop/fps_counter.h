#pragma once

#include "next_extend_location.h"
#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>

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
    using Time = std::chrono::steady_clock::time_point;
    bool pending{};
    Time visible_until{};
    void observe(bool active, Time due, Time now) {
        if (!active) *this = {};
        else if (now > due) pending = true;
    }
    bool on_draw(Time now) {
        if (pending) {
            // Start the hold on a drawn frame, even if the late field was skipped.
            visible_until = now + std::chrono::milliseconds(350);
            pending = false;
        }
        return now < visible_until;
    }
};

struct Sample {
    struct Reading {
        uint32_t update;
        uint64_t ns;
    };
    // Measure elapsed time across eight update intervals (about 133 ms at 60 FPS).
    std::array<Reading, 8> history{};
    unsigned oldest{};
    uint64_t last_sample_ns{};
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
            last_sample_ns = ns;
            history.fill({update, ns});
            return;
        }
        last_sample_ns = ns;
        const auto start = history[oldest];
        const auto elapsed = ns - start.ns;
        if (!elapsed) return;
        const auto updates = uint64_t(update - start.update);
        const auto per_second = [elapsed](uint64_t count) {
            return unsigned((count * 1'000'000'000ull + elapsed / 2) / elapsed);
        };
        if (update != last_update) {
            rate = per_second(updates);
            ready = true;
            history[oldest] = {update, ns};
            oldest = (oldest + 1) % history.size();
            last_update = update;
        } else if (ready) {
            // Bound the same rolling average while waiting for the next update.
            rate = std::min(rate, per_second(updates + 1));
        }
    }
};
} // namespace terra_fps
