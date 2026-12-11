#pragma once

#include "saturn/sh2.h"
#include <algorithm>
#include <array>
#include <cstdint>

namespace terra_collision {

using Vec = std::array<int64_t, 3>;  // world coordinates in guest 16.16 units
constexpr int64_t unit = 65536;
inline constexpr unsigned enemy_slots = 48, actor_size = 0xc0;
// The following 64 tasks can also own damageable objects (including the
// small Stage 5 targets). The last pool contains hostile shots.
inline constexpr unsigned target_slots = enemy_slots + 64;
enum class Kind { Box, Sphere, Point };
enum class Role { Player, Enemy, PlayerShot, EnemyShot, Pickup };
enum class Probe { Point, Width, Table, SweptPoint, Pickup };

struct Layout {
    uint32_t scene, tick, camera, selection, counts, bank, descriptors, sine, cosine;
    uint32_t enemy_pool;
    bool arcade;
};

inline constexpr Layout arcade{0x0608da80, 0x060bd9a8, 0x0608db58, 0x060cc248, 0x060cc250,
    0x060ca248, 0x06064e20, 0x0604c550, 0x0604c5d0, 0x060855c0, true};
inline constexpr Layout saturn{0x0608ffb8, 0x060c552c, 0x060900e0, 0x060d3da0, 0x060d3da8,
    0x060d1da0, 0x0606e168, 0x060509c8, 0x06050a48, 0x06087af8, false};

struct Shape {
    Vec low{}, high{}; // sphere/point: low is center, sphere high[0] is radius
    Kind kind{};
    Role role{};
    uint32_t owner{};
    bool operator==(const Shape&) const = default;
};

// A fixed, host-only snapshot. No guest stores, instruction charges, clocks,
// controller inputs, replay fields or serialised data are affected.
struct Queries {
    std::array<Shape, 1024> shapes{};
    unsigned count = 0;
    uint32_t tick = 0;
};
inline bool enabled = false;
inline std::array<Queries, 2> queries;
inline unsigned writing = 0;
struct Pickups {
    struct Item { uint32_t owner = 0, radius = 0; };
    std::array<Item, 384> items{};
    unsigned count = 0;
    uint32_t tick = 0;
};
inline Pickups pickups;
inline Queries& active_queries() { return queries[writing]; }
inline const Queries& completed_queries() { return queries[writing ^ 1]; }

inline bool high_ram(uint32_t a, unsigned size) {
    return a >= 0x06000000 && a <= 0x06100000 - size;
}
inline Vec read_vec(uint32_t addr) {
    return {int32_t(ld32(addr)), int32_t(ld32(addr + 4)), int32_t(ld32(addr + 8))};
}
inline bool combat(const Layout& l) {
    const unsigned scene = ld16(l.scene);
    return (scene == 0x0602 || (!l.arcade && scene == 0x0702)) && ld32(l.tick) != 0;
}
inline void toggle(bool value) {
    if (enabled == value) return;
    enabled = value;
    for (auto& q : queries) q.count = q.tick = 0;
    pickups.count = pickups.tick = 0;
}
inline Role classify(const Layout& l, uint32_t owner, unsigned mask, bool point) {
    // The player update registers the same 0xa5 collision class for either
    // pilot. Enemies are allocated in the fixed 48-slot hull pool. Bit 1
    // distinguishes the other player attack records/queries (gun, web, bomb)
    // from the hostile shots in each observed arcade/console pattern.
    if (mask == 0xa5) return Role::Player;
    const auto pool = l.enemy_pool;
    if (owner >= pool && owner < pool + enemy_slots * actor_size && (owner - pool) % actor_size == 0)
        return Role::Enemy;
    return !point && (mask & 2) ? Role::PlayerShot : Role::EnemyShot;
}
inline void add(Queries& q, const Shape& shape) {
    if (q.count >= q.shapes.size()) return;
    // A routine may ask the same question twice in one update. Scan only
    // the nearest eight entries to avoid turning dense bullet patterns into
    // quadratic work. Duplicates farther apart only overdraw the same line.
    for (unsigned i = q.count > 8 ? q.count - 8 : 0; i < q.count; ++i)
        if (q.shapes[i] == shape) return;
    q.shapes[q.count++] = shape;
}
inline Shape box(Vec a, Vec b, Role role, uint32_t owner) {
    for (unsigned axis = 0; axis != a.size(); ++axis)
        if (a[axis] > b[axis]) std::swap(a[axis], b[axis]);
    return {a, b, Kind::Box, role, owner};
}
inline Shape sphere(Vec center, int64_t radius, Role role, uint32_t owner) {
    return {center, {radius, 0, 0}, radius ? Kind::Sphere : Kind::Point, role, owner};
}
inline Vec offset(Vec a, const Vec& b) {
    for (unsigned i = 0; i != a.size(); ++i) a[i] += b[i];
    return a;
}
inline bool pickup_active(uint32_t owner) {
    // Both native pickup actors mark themselves type 0x0b. Only state 1
    // calls the collection query; later score graphics and despawn do not.
    return high_ram(owner, 0x40) && ld8(owner) == 0x0b && ld8(owner + 2) == 1;
}

inline void capture_pickup(uint32_t owner, uint32_t radius, uint32_t tick) {
    if (!pickup_active(owner) || int32_t(radius) <= 0) return;
    if (pickups.tick != tick) {
        pickups.tick = tick;
        pickups.count = 0;
    }
    // Usually each item asks exactly once. Repeated calls use the most
    // recent native radius and never allocate another visible shape.
    for (unsigned i = 0; i < pickups.count; ++i) {
        if (pickups.items[i].owner != owner) continue;
        pickups.items[i].radius = radius;
        return;
    }
    if (pickups.count < pickups.items.size())
        pickups.items[pickups.count++] = {owner, radius};
}

template<class Emit>
void visible_pickups(const Layout& l, Emit emit) {
    if (!enabled || !pickups.count || !combat(l)) return;
    const auto tick = ld32(l.tick);
    if (pickups.tick != tick && pickups.tick + 1 != tick) return;
    for (unsigned i = 0; i < pickups.count; ++i) {
        const auto& item = pickups.items[i];
        // A successful native query changes the actor immediately in the
        // same update. Revalidate its live state at paint time, and use its
        // current center rather than leaving an outline at the old position.
        if (pickup_active(item.owner))
            emit(sphere(read_vec(item.owner + 0x34), item.radius, Role::Pickup, item.owner));
    }
}

// Ordinary actors often initialise only +92. +94 may still belong to an
// earlier occupant. Remember the first pre-damage value even with the HUD
// off, so turning it on after a hit doesn't present a full bar.
struct DamageTarget {
    uint32_t tick{}, routine{}, type{};
    int maximum{};

    bool matches(uint32_t actor, uint32_t now) const {
        return now - tick <= 1 && type == ld8(actor) && routine == ld32(actor + 4);
    }
};
inline std::array<DamageTarget, target_slots> damage_targets;

inline void observe_target(const Layout& l, uint32_t actor, bool recovering) {
    const auto offset = actor - l.enemy_pool;
    if (offset >= target_slots * actor_size || offset % actor_size || !combat(l)) return;
    auto& target = damage_targets[offset / actor_size];
    const int hp = int16_t(ld16(actor + 0x92));
    if (hp <= 0 || !ld8(actor) || !ld8(actor + 0x91)) {
        target = {};
        return;
    }
    const auto tick = ld32(l.tick);
    if (!target.matches(actor, tick)) {
        // A contact-only query can keep an existing bar during hit flash,
        // but can't establish a new damage pool (e.g. an explosion).
        if (recovering) return;
        target = {tick, ld32(actor + 4), ld8(actor), hp};
    } else {
        target.maximum = std::max(target.maximum, hp);
        target.tick = tick;
    }
}

inline void capture(const SH2Context& c, const Layout& l, Probe probe) {
    if (c.cpu) return;
    if (probe == Probe::Table)
        observe_target(l, c.r[4], c.r[6] != 0);
    // Only this radius-test caller subtracts the result from the owner's HP.
    else if (probe == Probe::Width && c.pr == (l.arcade ? 0x060247e6u : 0x060279eeu))
        observe_target(l, c.r[4], false);
    if (!enabled || !combat(l)) return;
    if (probe == Probe::Pickup) {
        capture_pickup(c.r[4], c.r[5], ld32(l.tick));
        return;
    }
    const auto owner = c.r[probe == Probe::SweptPoint ? 9 : 4];
    if (!high_ram(owner, 0x94)) return;
    const auto tick = ld32(l.tick);
    if (active_queries().tick != tick) {
        if (active_queries().tick + 1 != tick) {
            active_queries().count = 0;
            active_queries().tick = 0;
        }
        writing ^= 1;
        active_queries().tick = tick;
        active_queries().count = 0;
    }
    auto& active = active_queries();
    const auto mask = ld8(owner + 0x91);
    if (probe != Probe::Point && !mask) return;
    const Role role = classify(l, owner, mask, probe == Probe::Point);
    const Vec position = read_vec(owner + 0x34);
    if (probe == Probe::Point) {
        add(active, sphere(position, 0, role, owner));
        return;
    }
    if (probe == Probe::Width) {
        // The sphere-vs-sphere check uses this radius; the box-vs-sphere
        // branch trims it to half on each axis for its axis tests.
        const int64_t r = int32_t(c.r[5]);
        if (r > 0) add(active, sphere(position, r, role, owner));
        return;
    }
    if (probe == Probe::SweptPoint) {
        // Here the engine has advanced the sweep to the actual test center.
        // The sphere-vs-sphere branch adds the full radius kept at sp+76.
        if (high_ram(c.r[12], 12) && high_ram(c.r[15], 80))
            add(active, sphere(read_vec(c.r[12]), std::max<int64_t>(0, int32_t(ld32(c.r[15] + 76))),
                               role, owner));
        return;
    }
    const uint32_t index = ld16(owner + 0x8e);
    const uint32_t descriptor = l.descriptors + index * 8;
    if (descriptor >= l.camera || !high_ram(descriptor, 8)) return;
    const unsigned type = ld8(descriptor), n = ld8(descriptor + 1);
    const uint32_t shapes = ld32(descriptor + 4);
    if ((type != 0x40 && type != 0x80 && type != 0xc0) ||
        !n || !high_ram(shapes, n * 4)) return;
    for (unsigned i = 0; i != n; ++i) {
        const auto p = ld32(shapes + 4 * i);
        if (!high_ram(p, type == 0x80 ? 24 : 16)) continue;
        auto relative = read_vec(p);
        if (type == 0x40) {
            const unsigned angle = ld16(owner + 0x5e) >> 8;
            const int64_t s = int16_t(ld16(l.sine + angle * 2));
            const int64_t c = int16_t(ld16(l.cosine + angle * 2));
            const auto x = relative[0], y = relative[1];
            relative[0] = ((x * c) >> 8) - ((y * s) >> 8);
            relative[1] = ((x * s) >> 8) + ((y * c) >> 8);
            add(active, sphere(offset(position, relative), int32_t(ld32(p + 12)) / 2, role, owner));
        } else if (type == 0xc0) {
            add(active, sphere(offset(position, relative), int32_t(ld32(p + 12)), role, owner));
        } else {
            add(active, box(offset(position, relative), offset(position, read_vec(p + 12)), role, owner));
        }
    }
}

template<class Emit>
void registered(const Layout& l, bool preview, Emit emit) {
    // Collision pass has two tables. At swap the write bank is cleared and
    // the previous one published for collision queries. Early sprite preview
    // may already show the new update, so prefer its bank when it has entries.
    const auto write_bank = ld32(l.selection);
    const auto reading = ld32(l.selection + 4);
    if (write_bank > 1 || reading > 1) return;
    const auto use = preview && ld32(l.counts + 4 * write_bank) ? write_bank : reading;
    const auto count = std::min<unsigned>(128, ld32(l.counts + 4 * use));
    for (unsigned i = 0; i != count; ++i) {
        const uint32_t address = l.bank + 4096 * use + 32 * i;
        const auto mask = ld8(address);
        if (!mask) continue; // noncollidable entry (e.g. invincibility)
        const uint32_t owner = ld32(address + 4);
        if (!high_ram(owner, 0x94)) continue;
        const Role role = classify(l, owner, mask, false);
        const auto position = read_vec(address + 8);
        const unsigned kind = ld8(address + 1);
        if (kind == 0x80) emit(box(position, read_vec(address + 20), role, owner));
        else if (kind == 0xc0) emit(sphere(position, int32_t(ld32(address + 20)), role, owner));
    }
}

} // namespace terra_collision
