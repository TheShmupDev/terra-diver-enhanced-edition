#pragma once
#include "collision_overlay.h"

int sh2_active_slots();
const SH2Module* sh2_active_slot(int i);

namespace terra_points {

struct Mark {
    terra_collision::Vec world{};
    uint32_t points{};
    uint64_t serial{}; // 0 for a live label; monotonically increasing for awards.
    uint32_t tick{}, owner{};
};
struct Base { uint32_t module, routine, value; };
struct DeathSite { uint32_t module, return_pc; };
#include "point_base_catalog.inc"

inline constexpr unsigned enemy_slots = 48, actor_size = 0xc0;
inline bool show_live{}, show_awards{};
inline uint64_t epoch{}, serial{};
inline uint32_t stage{}, newest_tick{};
inline std::array<Mark, 64> ring{};
inline unsigned received{};

inline void clear() {
    received = 0;
    newest_tick = stage = 0;
    ++epoch;
}
inline void configure(bool live, bool award) {
    if (show_awards != award) clear();
    show_live = live;
    show_awards = award;
}
inline uint32_t active_stage() {
    for (int i = 0; i < sh2_active_slots(); ++i) {
        const auto* m = sh2_active_slot(i);
        if (m && m->base == 0x060e0000) return m->crc;
    }
    return 0;
}
inline bool live_slot(const terra_collision::Layout& l, uint32_t actor) {
    return actor >= l.enemy_pool && actor-l.enemy_pool < enemy_slots*actor_size &&
           (actor-l.enemy_pool)%actor_size == 0 && ld8(actor) != 0;
}
inline const Base* value_for(uint32_t module, uint32_t routine) {
    // Missing is distinct from a verified zero. A numeric label is never
    // inferred from HP, earlier deaths, the sprite, or another stage image.
    for (const auto& row : bases)
        if (row.module == module && row.routine == routine) return &row;
    return nullptr;
}
inline bool death_site(uint32_t module, uint32_t return_pc) {
    for (const auto& row : death_sites)
        if (row.module == module && row.return_pc == return_pc) return true;
    return false;
}
inline void on_combat_tick(uint32_t module, uint32_t tick) {
    if (stage != module || (newest_tick && tick < newest_tick)) clear();
    stage = module;
    newest_tick = tick;
}
template<class Emit>
void live_enemies(const terra_collision::Layout& l, Emit emit) {
    if (!show_live || !terra_collision::combat(l)) return;
    const auto module = active_stage();
    if (!module) return;
    const auto tick = ld32(l.tick);
    for (unsigned i = 0; i < enemy_slots; ++i) {
        const auto actor = l.enemy_pool + i*actor_size;
        if (!live_slot(l, actor) || !ld8(actor + 0x91) || int16_t(ld16(actor + 0x92)) <= 0) continue;
        const auto* value = value_for(module, ld32(actor + 4));
        if (value) emit(Mark{terra_collision::read_vec(actor + 0x34), value->value, 0, tick, actor});
    }
}

struct BeforeStore { Mark mark{}; uint32_t total_address{}, original{}; };
inline BeforeStore before_store(const SH2Context& c, const terra_collision::Layout& l) {
    if (!show_awards || c.cpu || !terra_collision::combat(l)) return {};
    const auto actor = c.r[13];
    if (!live_slot(l, actor) || !terra_collision::high_ram(c.r[15], 8)) return {};
    const uint32_t player1 = l.arcade ? 0x060bda30u : 0x060c55b4u;
    const uint32_t score = c.r[4];
    if (score != player1 && score != player1 + 4) return {};
    // Original code saves the actor caller PR above MACL. Live PR may
    // change in the extend/SFX callbacks after the first player store.
    const auto module = active_stage();
    if (!module || !death_site(module, ld32(c.r[15] + 4))) return {};
    const auto tick = ld32(l.tick);
    on_combat_tick(module, tick);
    return {{terra_collision::read_vec(actor + 0x34), 0, 0, tick, actor}, score, ld32(score)};
}
inline void after_store(const BeforeStore& before, const terra_collision::Layout&) {
    if (!before.total_address) return;
    const auto after = ld32(before.total_address);
    const auto delta = after - before.original;
    if (delta > 100000000) return;
    // A death may score to both players. Show the first actual award once.
    for (unsigned i = 0; i < std::min<unsigned>(received, ring.size()); ++i) {
        const auto& recent = ring[(received-i-1)%ring.size()];
        if (recent.tick != before.mark.tick) break;
        if (recent.owner == before.mark.owner) return;
    }
    auto event = before.mark;
    event.points = delta;
    event.serial = ++serial;
    ring[received++%ring.size()] = event;
}
template<class Emit>
void awards(const terra_collision::Layout& l, Emit emit) {
    if (!show_awards) return;
    if (!terra_collision::combat(l)) {
        if (stage || received) clear();
        return;
    }
    const auto module = active_stage();
    const auto tick = ld32(l.tick);
    on_combat_tick(module, tick);
    for (auto i = received-std::min<unsigned>(received, ring.size()); i < received; ++i)
        emit(ring[i%ring.size()]);
}
}
