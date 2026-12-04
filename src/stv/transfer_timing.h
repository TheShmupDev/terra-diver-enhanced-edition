#pragma once
#include "saturn/sh2.h"
#include "../combat_timing.h"
#include "enhanced.h"

// The cabinet HUD displays one digit for stocks above five. Keep excess
// bombs by player so the original firing and respawn routines still work.
inline void enhanced_collect_bomb(SH2Context& cpu) {
    const unsigned player = ld32(cpu.r[14]) & 1;
    const auto address = enhanced::stock_address + player;
    const unsigned stock = ld8(address);
    if (stock < 9) st8(address, stock + 1);
    else if (enhanced::reserve[player] != UINT32_MAX) ++enhanced::reserve[player];
    const auto saved = cpu;
    cpu.r[4] = player;
    sh2_call(cpu, 0x0602040c);
    const auto budget = cpu.budget;
    cpu = saved;
    cpu.budget = budget;
}

inline bool enhanced_spend_reserve(unsigned address) {
    auto& count = enhanced::reserve[address - enhanced::stock_address];
    if (!count) return false;
    --count;
    return true;
}

namespace stv_timing {
void poll_copy_dma();

// The machine scheduler grants a poll slot per 400 ns. Carry the fraction
// across transfers so short runs and individual literal bytes cost time too.
inline unsigned remainder_ns[2]{};
inline unsigned bus_remainder_ns{};

inline void advance(SH2Context& cpu, unsigned extra_ns) {
    // The cabinet streams graphics and rewrites tilemaps during live play.
    // Charging those transfers alone can still push an update past VBlank.
    if (terra_timing::fast_combat && !cpu.cpu) return;
    const unsigned elapsed = remainder_ns[cpu.cpu] + extra_ns;
    remainder_ns[cpu.cpu] = elapsed % 400;
    for (unsigned slots = elapsed / 400; slots > 0; --slots) {
        SH2_POLL(cpu);
    }
}

inline bool stage_loading() {
    return ld8(0x0608da80) == 6 && ld32(0x060bd9a8) == 0;
}

inline bool credits_page() {
    return ld16(0x0608da80) == 0x0502;
}

// The Stage 4 and 5 overlays occupy adjacent odd-lane ranges in JUET.
// Both ROM-to-high-RAM loops take 24 SH-2 clocks per output byte.
// The branch already charges 400 ns of the 838 ns iteration at 352 dots.
inline bool stage_overlay_copy(const SH2Context& cpu) {
    return cpu.r[4] >= 0x22160000u && cpu.r[4] < 0x2219c000u &&
           (cpu.r[5] & 0x1ff00000u) == 0x06000000u && stage_loading();
}

inline bool sound_ram(uint32_t address) {
    return (address & 0x1ff80000u) == 0x05a00000u;
}

// The cabinet BIOS unpacks artwork into sprite RAM. The 400 ns loop poll
// covers an 11-clock literal. Reading previous output back from VDP1 takes
// 42 clocks per copied byte (~1,467 ns including the poll).
inline unsigned bios_unpack_ns(uint32_t destination, bool back_reference) {
    if ((destination & 0x1ff80000u) != 0x05c00000u) return 1230;
    return back_reference ? 1067 : 0;
}

inline void ram_fill(SH2Context& cpu, uint32_t address) {
    // The reset firmware fills both banks with the same instruction loop.
    // It advances ~32,100 longwords per field in low RAM and ~89,800 in high RAM.
    unsigned ns = 400;
    if ((address & 0x1fe00000u) == 0x00200000u) ns = 524;
    if ((address & 0x1e000000u) == 0x06000000u) ns = 186;
    advance(cpu, ns);
}

inline bool cartridge_to_sound_ram(const SH2Context& cpu) {
    return sound_ram(cpu.r[4]) && (cpu.r[0] & 0x1e000000u) == 0x02000000u;
}
}
