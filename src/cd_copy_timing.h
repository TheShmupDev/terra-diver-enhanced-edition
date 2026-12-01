#pragma once

#include "cd_command_timing.h"
#include "combat_timing.h"

uint64_t onchip_phi_ns(uint64_t clocks);

namespace terra_timing {

inline unsigned cd_bus_units(unsigned clocks) {
    const unsigned time = unsigned(onchip_phi_ns(clocks)) * units_per_slot + terra_cd::copy_remainder;
    terra_cd::copy_remainder = time % 400;
    return time / 400;
}

inline unsigned cd_register_clocks(uint32_t address, int size, bool read) {
    // An SCU read fetches both 16-bit halves of the CD bus. The data FIFO
    // has its own timing in the GFS copy loop below.
    if (address >= 0x05890008u && address <= 0x05890027u)
        return read || size == 4 ? 16 : 8;
    if ((address & 0xffffff00u) == 0x05fe0000u)
        return read ? 8 : 4;
    return 0;
}

// Time one iteration of the Rev A GFS longword copy from the CD data FIFO.
// The measured intervals include the destination store and the loop branch.
inline unsigned cd_fifo_copy_units(uint32_t source, uint32_t destination, unsigned ordinary_units) {
    if (!terra_cd::timed_access || source >= 0x40000000u || destination >= 0x40000000u ||
        (source & 0x07ffffffu) != 0x05818000u)
        return ordinary_units;

    const uint32_t physical = destination & 0x07ffffffu;
    unsigned clocks;
    if ((physical & 0x07e00000u) == 0x00200000u)
        clocks = 33;  // Low work RAM
    else if ((physical & 0x07f80000u) == 0x05a00000u)
        clocks = 32;  // Sound RAM
    else if ((physical & 0x06000000u) == 0x06000000u)
        clocks = 24;  // High work RAM
    else
        return ordinary_units;

    // The FIFO register read consumes one 400 ns slot in the MMIO layer.
    // Carry the fractional issue unit into the next transfer.
    return cd_bus_units(clocks) - units_per_slot;
}

} // namespace terra_timing
