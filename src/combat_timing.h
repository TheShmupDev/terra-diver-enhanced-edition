#pragma once

#include "saturn/sh2.h"
#include "gameplay_speed.h"

namespace terra_timing {

// A master scheduler slot represents 400 ns. Fifteen weighted issue units per
// slot approximate the measured workload of the translated combat loop.
inline constexpr unsigned units_per_slot = 15;
inline bool combat_active = false, fast_combat = false;
inline unsigned pending_issue_units = 0;

class CombatLoop {
    bool previous_combat_state, previous_fast_state;

  public:
    CombatLoop() : previous_combat_state(combat_active), previous_fast_state(fast_combat) {}
    void select(const SH2Context& cpu, bool playing) {
        if (!cpu.cpu) {
            combat_active = playing;
            fast_combat = false;
        }
    }
    void select_gameplay(const SH2Context& cpu, bool playing) {
        select(cpu, playing && !no_slowdown);
        if (!cpu.cpu) fast_combat = playing && no_slowdown;
    }
    ~CombatLoop() {
        combat_active = previous_combat_state;
        fast_combat = previous_fast_state;
    }
};

inline void advance(SH2Context& cpu, unsigned units) {
    if (!combat_active || cpu.cpu)
        return;
    const unsigned total = pending_issue_units + units;
    // Commit the fraction before polling. A device interrupt can run more
    // translated instructions before control returns to this block.
    pending_issue_units = total % units_per_slot;
    for (unsigned slots = total / units_per_slot; slots; --slots)
        SH2_POLL(cpu);
}

inline void wait_poll(SH2Context& cpu) {
    if (!combat_active || cpu.cpu)
        SH2_POLL(cpu);
}

// Keep device and interrupt service points during fast combat, but charge
// one issue unit per branch instead of a full slot. The game's two display
// wait loops use wait_poll directly so audio and video keep their cadence.
inline void branch_poll(SH2Context& cpu) {
    if (fast_combat && !cpu.cpu) {
        if (++pending_issue_units < units_per_slot) return;
        pending_issue_units = 0;
    }
    wait_poll(cpu);
}

} // namespace terra_timing
