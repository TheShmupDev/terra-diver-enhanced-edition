#pragma once

#include "collision_overlay.h"
#include <span>

namespace terra_boss {
struct Health {
    int current{}, maximum{};
    bool main{};
};

// The stages share an address range. Match both the loaded image and the
// actor callback, since several parts also share a type (all of Stage 2).
enum class Role { Part, Main, Shared };
struct Target {
    uint16_t arcade, saturn; // offsets in the active stage image
    uint8_t type, last_phase;
    Role role = Role::Part;
};
inline constexpr Target stage1[] = {
    {0x16a8, 0x1718, 0x50, 21, Role::Main},
    {0x0c64, 0x0cd4, 0x51, 1},
    {0x0e94, 0x0f04, 0x54, 17},
};
inline constexpr Target stage2[] = {
    {0x0ec0, 0x0f6c, 0x99, 14, Role::Main},
    {0x1a84, 0x1b3c, 0x99, 2},
    {0x24b0, 0x2568, 0x99, 3},
    {0x2cbc, 0x2d74, 0x99, 3},
    {0x2f68, 0x3020, 0x99, 1, Role::Shared},
    {0x38a4, 0x395c, 0x99, 5},
    {0x3cea, 0x3da2, 0x99, 4},
};
// The 7f controller retains its initial HP. Only 7e takes core damage.
inline constexpr Target stage3[] = {
    {0x2c28, 0x2ce6, 0x7e, 3, Role::Main},
    {0x11f0, 0x1264, 0x7a, 12},
    {0x21f8, 0x229c, 0x7b, 2},
    {0x25e8, 0x268c, 0x7c, 5},
    {0x289a, 0x29b0, 0x7d, 6},
};
// The articulated limbs are drawn by separate tasks but have no damage pool.
inline constexpr Target stage4[] = {{0x2480, 0x2508, 0x7f, 14, Role::Main}};
inline constexpr Target stage5[] = {
    {0x0a7c, 0x0aa0, 0x78, 5},
    {0x0d3a, 0x0d5e, 0x77, 9},
    {0x1364, 0x1388, 0x76, 6},
    {0x18c6, 0x18ea, 0x75, 5},
    {0x1e1a, 0x1e3e, 0x73, 1},
    {0x2244, 0x2268, 0x71, 1},
    // The separating craft owns the damage check, not its carrier (70).
    {0x4d1c, 0x4d9c, 0x7a, 17, Role::Main},
    {0x394c, 0x39cc, 0x7d, 8},
    {0x3df0, 0x3e70, 0x7c, 4},
    {0x446c, 0x44ec, 0x7b, 7},
};
inline constexpr Target stage6[] = {
    {0x838c, 0x8564, 0x9d, 10, Role::Main},
    {0x8fa6, 0x9184, 0xa0, 5},
    {0x93c0, 0x95a0, 0x9e, 2},
    {0x9798, 0x9978, 0xa2, 2},
    {0x1d08, 0x1e80, 0x79, 7},
    {0x20f0, 0x2268, 0x7a, 4},
    {0x25b8, 0x2730, 0x7b, 4},
    {0x2a04, 0x2b7c, 0x7d, 9},
    {0x3368, 0x34f0, 0x7e, 5},
    {0x3ce0, 0x3eba, 0x75, 3},
    {0x3f20, 0x40f8, 0x74, 7},
    {0x4f38, 0x5110, 0x76, 11, Role::Main},
    {0x596c, 0x5b44, 0x77, 2},
    {0x5ba6, 0x5d7e, 0x7f, 1},
    {0x6660, 0x6838, 0xa4, 5, Role::Main},
};
using Targets = std::span<const Target>;
// Stage 5 creates a pair of temporary targets in slots 256..319, immediately
// after the 48 enemies. They take damage only while attached (phase 1).
inline constexpr unsigned max_slots = terra_collision::target_slots;
inline unsigned slot_count(Targets roster) {
    return roster.data() == stage5 ? max_slots : terra_collision::enemy_slots;
}

inline Targets targets(bool arcade, uint32_t module) {
    static constexpr struct { uint32_t arcade, saturn; Targets targets; } stages[] = {
        {0xb9b4ddc3, 0x19a54d2e, stage1}, {0xcf49732d, 0xeac5bf0f, stage2},
        {0x3db79abf, 0x96edbaeb, stage3}, {0xd83ef92e, 0x4a932d6d, stage4},
        {0xbe6f0372, 0x02acb667, stage5}, {0x4078c009, 0xdf21dbf1, stage6},
    };
    for (const auto& stage : stages)
        if (module == (arcade ? stage.arcade : stage.saturn)) return stage.targets;
    return {};
}

// Each Stage 2 rotor adds its four hit areas' initial HP to the owner's
// +92. Each hit area then mirrors that total in +92 but keeps its own +94.
inline bool rotor_proxy(const terra_collision::Layout& l, uint32_t actor) {
    return ld8(actor) == 0x99 && ld32(actor + 4) == (l.arcade ? 0x060e35a0u : 0x060e3658u);
}
inline int shared_maximum(const terra_collision::Layout& l, uint32_t owner) {
    int total = 0;
    for (unsigned i = 0; i < terra_collision::enemy_slots; ++i) {
        const auto actor = l.enemy_pool + i * terra_collision::actor_size;
        if (rotor_proxy(l, actor) && ld32(actor + 8) == owner)
            total += int16_t(ld16(actor + 0x94));
    }
    return total;
}

inline Health read(const terra_collision::Layout& l, Targets roster, uint32_t actor, int hp,
                   int observed_maximum = 0) {
    const auto type = ld8(actor), phase = ld8(actor + 2);
    if (!phase || hp <= 0) return {};
    const auto routine = ld32(actor + 4);
    for (const auto& target : roster) {
        if (type != target.type ||
            routine != 0x060e0000u + (l.arcade ? target.arcade : target.saturn)) continue;
        if (phase > target.last_phase) return {};
        const bool shared = target.role == Role::Shared;
        if (!shared && !ld8(actor + 0x91)) return {};
        // The native rank-dependent initialisers write both words, including
        // when Stage 6 replaces the core's pool in the middle of the fight.
        const int maximum = shared ? shared_maximum(l, actor) : int16_t(ld16(actor + 0x94));
        if (maximum < hp) return {};
        return {hp, maximum, target.role == Role::Main};
    }
    // A known boss always uses the native pool above. Never expose the
    // individual collision proxies as extra enemies in the all-target HUD.
    if (observed_maximum < hp || !ld8(actor + 0x91) ||
        (roster.data() == stage2 && rotor_proxy(l, actor))) return {};
    return {hp, observed_maximum, false};
}
} // namespace terra_boss
