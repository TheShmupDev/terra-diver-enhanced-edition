#pragma once
#include "saturn/sh2.h"
#include "../combat_timing.h"

namespace stv_timing {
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

inline bool sound_ram(uint32_t address) {
    return (address & 0x1ff80000u) == 0x05a00000u;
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
