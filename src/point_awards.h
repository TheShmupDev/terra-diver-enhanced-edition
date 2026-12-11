#pragma once
#include "boss_health.h"

int sh2_active_slots();
const SH2Module* sh2_active_slot(int i);

namespace terra_points {

struct Mark {
    terra_collision::Vec world{};
    uint32_t points{};
    uint64_t serial{}; // 0 for a live label; monotonically increasing for awards.
    uint32_t tick{}, owner{};
    uint8_t multiplier_numerator{}, multiplier_denominator{};
};
struct Base { uint32_t module, routine, value; };
struct DeathSite { uint32_t module, return_pc; };
struct ResidentBase { bool arcade; uint32_t routine, return_pc, value; };
struct LivingPart { uint32_t module, routine, value; uint8_t type, first, last; };
struct LivingResident { bool arcade; uint32_t routine, value; uint8_t type; };
struct PhaseBase { uint32_t module, routine, value; uint8_t phase; };
struct TypedPhasePart { uint32_t module, routine, return_pc, value; uint8_t type, phase; };
struct OrdinaryPhaseDeath { uint32_t module, routine, return_pc, flags; uint8_t phase; };
#include "point_base_catalog.inc"

using terra_collision::enemy_slots;
using terra_collision::actor_size;
inline bool show_live{}, show_awards{};
inline uint64_t epoch{}, serial{};
inline uint32_t stage{}, newest_tick{};
inline std::array<Mark, 64> ring{};
inline unsigned received{};

inline void clear_awards() {
    received = 0;
    newest_tick = stage = 0;
    ++epoch;
}
inline void clear() {
    clear_awards();
    terra_collision::damage_targets.fill({});
}
inline void configure(bool live, bool award) {
    if (show_awards != award) clear_awards();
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
inline const ResidentBase* resident_value_for(bool arcade, uint32_t routine) {
    for (const auto& row : resident_bases)
        if (row.arcade == arcade && row.routine == routine) return &row;
    return nullptr;
}
inline const PhaseBase* phase_value_for(uint32_t module, uint32_t routine, uint8_t phase) {
    for (const auto& row : phase_bases)
        if (row.module == module && row.routine == routine && row.phase == phase) return &row;
    return nullptr;
}
inline bool death_site(uint32_t module, uint32_t return_pc) {
    for (const auto& row : death_sites)
        if (row.module == module && row.return_pc == return_pc) return true;
    return false;
}
inline void on_combat_tick(uint32_t module, uint32_t tick) {
    if (stage != module || (newest_tick && tick < newest_tick)) clear_awards();
    stage = module;
    newest_tick = tick;
}
inline const TypedPhasePart* typed_phase_part_for(uint32_t module, uint32_t routine,
                                                 uint8_t type, uint8_t phase) {
    for (const auto& part : typed_phase_parts)
        if (part.module == module && part.routine == routine && part.type == type && part.phase == phase)
            return &part;
    return nullptr;
}
// Live values follow the actor across its attack cycle. The much narrower
// score-store filters below still apply only to actual defeat events.
inline uint32_t living_value(const terra_collision::Layout& l, uint32_t module, uint32_t actor) {
    const auto routine = ld32(actor + 4);
    const auto type = ld8(actor), phase = ld8(actor + 2);
    if (!ld8(actor + 0x91)) {
        // Four Stage 2 collision actors transfer damage to one hull. Only
        // the hull owns the 50k award and it has no collision mask itself.
        // Some arriving tanks also activate their hit mask after spawning.
        if (phase != 1) return 0;
        const bool shared = type == 0x99 && routine == (l.arcade ? 0x060E2F68u : 0x060E3020u);
        const bool tank = (type == 0xE0 && routine == (l.arcade ? 0x060E4190u : 0x060E4238u)) ||
                          (type == 0xD9 && routine == (l.arcade ? 0x060E6A34u : 0x060E6B10u)) ||
                          (type == 0xDA && routine == (l.arcade ? 0x060E7454u : 0x060E7534u));
        const bool arriving = (type == 0xD3 && routine == (l.arcade ? 0x060394C0u : 0x0603CF8Cu)) ||
                              (type == 0xCB && routine == (l.arcade ? 0x0603B094u : 0x0603EB60u));
        if (!shared && !tank && !arriving) return 0;
    }
    if (routine < 0x060E0000) {
        if (const auto* row = resident_value_for(l.arcade, routine)) return row->value;
        for (const auto& row : living_residents)
            if (row.arcade == l.arcade && row.routine == routine && row.type == type) return row.value;
        return 0;
    }
    if (const auto* row = value_for(module, routine)) return row->value;
    if (const auto* row = phase_value_for(module, routine, phase)) return row->value;
    for (const auto& row : living_parts)
        if (row.module == module && row.routine == routine && row.type == type &&
            phase >= row.first && phase <= row.last) return row.value;
    return 0;
}
struct LiveMark : Mark {
    terra_boss::Health health;
};
template<class Emit>
void live_enemies(const terra_collision::Layout& l, Emit emit, bool boss_health = false, bool enemy_health = false) {
    const bool show_health = boss_health || enemy_health;
    if ((!show_live && !show_health) || !terra_collision::combat(l)) return;
    const auto module = active_stage();
    if (!module) return;
    const auto targets = show_health ? terra_boss::targets(l.arcade, module) : terra_boss::Targets{};
    const auto tick = ld32(l.tick);
    const auto slots = enemy_health ? terra_collision::target_slots : terra_boss::slot_count(targets);
    for (unsigned i = 0; i < slots; ++i) {
        const auto actor = l.enemy_pool + i*actor_size;
        const auto type = ld8(actor);
        if (!type || (!enemy_health && i >= enemy_slots && type != 0x73)) continue;
        const int hp = int16_t(ld16(actor + 0x92));
        if (hp <= 0) continue;
        const auto points = show_live && i < enemy_slots ? living_value(l, module, actor) : 0;
        const auto& target = terra_collision::damage_targets[i];
        const int maximum = enemy_health && target.matches(actor, tick) ? target.maximum : 0;
        const auto health = show_health ? terra_boss::read(l, targets, actor, hp, maximum) : terra_boss::Health{};
        if (points || health.current)
            emit(LiveMark{{terra_collision::read_vec(actor + 0x34), points, 0, tick, actor}, health});
    }
}

struct Factor {
    uint8_t numerator{}, denominator{};
    constexpr bool operator==(const Factor&) const = default;
};
constexpr Factor native_factor(uint32_t tag) {
    // Native actor scoring routines:
    //   JUET 06026F26 (resolved at 06026F9E), Rev A 0602A246 (0602A2BE).
    // r14 is callee-saved: 0 = ordinary, 0x82 = one arithmetic shift,
    // 0x84 = two shifts. For the web-counter branch (signed 3..127),
    // the original adds 0xfe, then uses the low byte as the factor.
    // This preserves the exact rule for truncated or zero awards too.
    if (tag == 0) return {1, 1};
    if (tag == 0x82) return {1, 2};
    if (tag == 0x84) return {1, 4};
    if (tag >= 0x101 && tag <= 0x17d) return {static_cast<uint8_t>(tag), 1};
    return {};
}
struct BeforeStore {
    Mark mark{};
    uint32_t total_address{}, original{}, native_amount{};
};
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
    const auto return_pc = ld32(c.r[15] + 4);
    if (!module) return {};
    const auto routine = ld32(actor + 4);
    bool ordinary_death = death_site(module, return_pc);
    if (!ordinary_death) {
        const auto phase = ld8(actor + 2);
        for (const auto& row : ordinary_phase_deaths)
            if (row.module == module && row.routine == routine && row.return_pc == return_pc &&
                row.phase == phase && !(ld16(row.flags) & 0x0200u)) ordinary_death = true;
    }
    if (!ordinary_death) {
        const auto* value = resident_value_for(l.arcade, routine);
        const auto* part = typed_phase_part_for(module, routine, ld8(actor), ld8(actor + 2));
        if ((!value || value->return_pc != return_pc) && (!part || part->return_pc != return_pc)) return {};
    }
    const auto tick = ld32(l.tick);
    on_combat_tick(module, tick);
    const auto factor = native_factor(c.r[14]);
    return {{terra_collision::read_vec(actor + 0x34), 0, 0, tick, actor,
             factor.numerator, factor.denominator}, score, ld32(score), c.r[12]};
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
    if (delta != before.native_amount) {
        event.multiplier_numerator = 0;
        event.multiplier_denominator = 0;
    }
    event.serial = ++serial;
    ring[received++%ring.size()] = event;
}
template<class Emit>
void awards(const terra_collision::Layout& l, Emit emit) {
    if (!show_awards) return;
    if (!terra_collision::combat(l)) {
        if (stage || received) clear_awards();
        return;
    }
    const auto module = active_stage();
    const auto tick = ld32(l.tick);
    on_combat_tick(module, tick);
    for (auto i = received-std::min<unsigned>(received, ring.size()); i < received; ++i)
        emit(ring[i%ring.size()]);
}
}
