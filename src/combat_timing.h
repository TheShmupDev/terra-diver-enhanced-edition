#pragma once

#include "saturn/sh2.h"

namespace terra_timing {

// A master scheduler slot represents 400 ns. Fifteen weighted issue units per
// slot approximate the measured workload of the translated combat loop.
inline constexpr unsigned units_per_slot = 15;
inline bool combat_active = false;
inline unsigned remainder = 0;

class CombatLoop {
    bool previous;
public:
    CombatLoop() : previous(combat_active) {}
    void select(const SH2Context& cpu, bool playing) {
        if (!cpu.cpu) combat_active = playing;
    }
    ~CombatLoop() { combat_active = previous; }
};

inline void advance(SH2Context& cpu, unsigned units) {
    if (!combat_active || cpu.cpu) return;
    const unsigned total = remainder + units;
    // Commit the fraction before polling. A device interrupt can run more
    // translated instructions before control returns to this block.
    remainder = total % units_per_slot;
    for (unsigned slots = total / units_per_slot; slots; --slots) SH2_POLL(cpu);
}

inline void branch_poll(SH2Context& cpu) {
    if (!combat_active || cpu.cpu) SH2_POLL(cpu);
}

}  // namespace terra_timing
