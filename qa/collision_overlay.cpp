#include "collision_overlay.h"
#include <cstdlib>
#include <cstring>
#include <iostream>

using namespace terra_collision;
uint8_t g_wram_h[0x100000], g_wram_l[0x100000];
uint32_t sh2_io_read(uint32_t, int) { std::abort(); }

static void word(uint32_t address, uint32_t v, int n = 4) {
    for (int i = n - 1; i >= 0; --i, v >>= 8) g_wram_h[(address + i) & 0xfffff] = uint8_t(v);
}

static void require(bool result) {
    if (!result) std::abort();
}

static void check(const Layout& l) {
    toggle(false);
    std::memset(g_wram_h, 0, sizeof g_wram_h);
    constexpr uint32_t pilot = 0x06072000, shot = 0x06072400;
    word(l.scene, 0x0602, 2);
    word(l.tick, 20);
    word(l.selection, 1);
    word(l.selection + 4, 0);
    word(l.counts, 4);
    word(l.counts + 4, 1);
    const unsigned masks[]{0xa5, 0x22, 0x36, 0x41};
    const uint32_t owners[]{pilot, l.enemy_pool + 0xc0, shot, shot + 0xc0};
    for (unsigned i = 0; i != 5; ++i) {
        const auto p = l.bank + (i < 4 ? i * 32 : 4096);
        word(p, masks[i % 4], 1);
        word(p + 1, i == 2 ? 0xc0 : 0x80, 1);
        word(p + 4, owners[i % 4]);
        word(p + 8, 10 * unit);
        word(p + 12, 9 * unit);
        word(p + 16, 8 * unit);
        word(p + 20, unit);
        word(p + 24, 2 * unit);
        word(p + 28, 3 * unit);
    }
    unsigned seen = 0, count = 0;
    registered(l, false, [&](const Shape& s) {
        seen |= 1 << unsigned(s.role);
        ++count;
        if (s.kind == Kind::Box) require(s.low[0] == unit && s.high[0] == 10 * unit);
        if (s.kind == Kind::Sphere) require(s.low[0] == 10 * unit && s.high[0] == unit);
    });
    require(seen == 15 && count == 4);
    count = 0;
    registered(l, true, [&](const Shape& s) { require(s.role == Role::Player); ++count; });
    require(count == 1);
    SH2Context guest{};
    guest.r[4] = shot;
    guest.r[5] = 4 * unit;
    word(shot + 0x91, 2, 1);
    word(shot + 0x34, 3 * unit);
    capture(guest, l, Probe::Width);
    require(active_queries().count == 0);
    toggle(true);
    capture(guest, l, Probe::Width);
    capture(guest, l, Probe::Width);
    require(active_queries().count == 1 && active_queries().tick == 20);
    require(active_queries().shapes[0] == sphere({3 * unit, 0, 0}, 4 * unit, Role::PlayerShot, shot));
    word(l.tick, 21);
    capture(guest, l, Probe::Width);
    require(completed_queries().count == 1 && completed_queries().tick == 20);
    word(l.tick, 3);
    capture(guest, l, Probe::Width);
    require(completed_queries().count == 0 && active_queries().tick == 3);
    guest.r[9] = shot;
    guest.r[12] = shot + 0x34;
    guest.r[15] = 0x060fe000;
    word(guest.r[15] + 76, 16 * unit);
    capture(guest, l, Probe::SweptPoint);
    require(active_queries().count == 2 && active_queries().shapes[1].high[0] == 16 * unit);
    constexpr uint32_t item = 0x06073000;
    constexpr uint32_t r = 24 * unit;
    word(item, 0x0b, 1);
    word(item + 2, 1, 1);
    word(item + 0x34, 11 * unit);
    word(item + 0x38, 21 * unit);
    word(item + 0x3c, 31 * unit);
    guest.r[4] = item;
    guest.r[5] = r;
    capture(guest, l, Probe::Pickup);
    capture(guest, l, Probe::Pickup);
    auto pickup_count = [&] {
        unsigned n = 0;
        visible_pickups(l, [&](const Shape& shape) {
            require(shape == sphere({11 * unit, 21 * unit, 31 * unit}, r, Role::Pickup, item));
            ++n;
        });
        return n;
    };
    require(pickup_count() == 1); // One real radius, even for repeated probe calls.
    word(item + 2, 2, 1);       // Native successful pickup score animation.
    require(pickup_count() == 0);
    word(item + 2, 1, 1);
    word(item, 0, 1);           // Native collect or despawn clears the type.
    require(pickup_count() == 0);
    word(item, 0x0b, 1);
    word(l.tick, 5);             // Same slot after restoring into another field.
    require(pickup_count() == 0);
    toggle(false);
    require(pickup_count() == 0 && pickups.count == 0);
    require(active_queries().count == 0 && completed_queries().count == 0);
}

int main() {
    check(arcade);
    check(saturn);
    std::cout << "Arcade and Saturn collision snapshot fixtures passed.\n";
}
