#pragma once
#include "collision_overlay.h"
#include "stv/enhanced.h"
#include <optional>

namespace terra_pickup_points {

struct Mark {
    terra_collision::Vec world{};
    uint32_t points{}, owner{};
};
struct Rules {
    uint32_t pool, item_callback, power, power_tier, power_table;
    uint32_t bombs, bomb_tier, bomb_table, score_flags;
};
inline constexpr Rules rules_for(bool arcade) {
    // Original pickup dispatchers: JUET 06015DB8; Saturn Rev A 06018054.
    // Values are native 32-bit award tables, not UI text or a guessed ladder.
    if (arcade) return {0x0607b9c0, 0x06015db8, 0x060bd9f2, 0x060bd9f8, 0x06062694,
                       0x060bda2a, 0x060bd9f9, 0x06062708, 0x060bd9a0};
    return {0x0607def8, 0x06018054, 0x060c5572, 0x060c557a, 0x0606b77c,
            0x060c55ae, 0x060c557b, 0x0606b7f0, 0x060c5524};
}

inline bool enabled{};
inline void configure(bool value) { enabled = value; }

// Value if the eligible player collects just this item now. Do not advance
// the tier, change stock, or assume an order for multiple on-screen pickups.
inline std::optional<uint32_t> predict(const Rules& q, unsigned kind, unsigned player) {
    if (player >= 2 || (kind != 0 && kind != 1 && kind != 3)) return std::nullopt;
    if (ld16(q.score_flags) & 0x80) return 0u; // Original award routine returns before scoring.
    if (kind != 3) {
        if (ld8(q.power + player) < 4) return 0u; // This pickup upgrades the weapon instead.
        const auto tier = ld8(q.power_tier);
        if (tier > 18) return std::nullopt;
        return ld32(q.power_table + 4*tier);
    }
    const auto stock = ld8(q.bombs + player);
    if (stock < 7) return 0u; // Native resolves the award before any reserve increase.
    if (stock > 9) return std::nullopt;
    // Use the same active patch as the collection routine. Step size, spend,
    // and misses change the live tier, which is read afresh for each frame.
    const auto tier = enhanced::bonus_index(ld8(q.bomb_tier));
    if (tier > 6) return std::nullopt;
    return ld32(q.bomb_table + 4*tier);
}

template<class Emit>
void visible(const terra_collision::Layout& l, Emit emit) {
    if (!enabled || !terra_collision::combat(l)) return;
    const auto q = rules_for(l.arcade);
    unsigned collectors = 0;
    for (unsigned seat = 0; seat < 2; ++seat) {
        const auto p = q.pool + (14 + seat)*0xc0;
        if (ld8(p) && ld8(p + 0x91) == 0xa5 && (ld16(p + 0x70) & 1) == seat)
            collectors |= 1u << seat;
    }
    if (!collectors) return;
    // Three predictions per player at most, no extra memory or ownership
    // state. For co-op omit values that depend on which pilot gets there.
    std::array<std::optional<uint32_t>, 4> values{};
    for (unsigned kind : {0u, 1u, 3u}) {
        auto v = predict(q, kind, collectors & 1 ? 0 : 1);
        if (collectors == 3 && predict(q, kind, 1) != v) v.reset();
        values[kind] = v;
    }
    for (unsigned n = 0; n < 384; ++n) {
        const auto a = q.pool + n*0xc0;
        if (!terra_collision::pickup_active(a) || ld32(a + 4) != q.item_callback) continue;
        const auto kind = ld16(a + 0x70);
        if (kind < values.size() && values[kind])
            emit(Mark{terra_collision::read_vec(a + 0x34), *values[kind], a});
    }
}
}
