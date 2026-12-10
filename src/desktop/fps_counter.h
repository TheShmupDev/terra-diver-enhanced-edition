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

// Compare the advancing emulated clock with wall time, never the guest's
// combat updates or the renderer's presentations. Consecutive windows
// prevent a single missed frame (or single large hitch) from blinking red.
struct HostBudget {
    uint64_t start_guest{}, start_host{}, last_guest{}, last_host{};
    unsigned consecutive{};
    bool initialized{}, behind{};
    void reset() { *this = {}; }
    void observe(bool active, uint64_t guest, uint64_t host) {
        if (!active) { reset(); return; }
        if (!initialized || guest <= last_guest || host < last_host ||
            host - last_host > 3'000'000'000ull) {
            *this = {guest, host, guest, host, 0, true, false};
            return;
        }
        last_guest = guest;
        last_host = host;
        const auto elapsed = host - start_host;
        if (elapsed < 1'000'000'000ull) return;
        const auto progress = guest - start_guest;
        const bool changed = behind ? progress >= elapsed * 97 / 100
                                    : progress < elapsed * 92 / 100;
        consecutive = changed ? consecutive + 1 : 0;
        if (consecutive == 2) { behind = !behind; consecutive = 0; }
        start_guest = guest;
        start_host = host;
    }
};

struct Sample {
    uint64_t start{}, last{};
    uint32_t first{}, previous{};
    unsigned rate{};
    HostBudget budget;
    bool ready{};
    void reset() { *this = {}; }
    void observe(bool active, uint32_t update, uint64_t ns) {
        if (!active || !update) { reset(); return; }
        if (!previous || update < previous || ns < last || ns - last > 3'000'000'000u) {
            *this = {ns, ns, update, update, 0, {}, false};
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
