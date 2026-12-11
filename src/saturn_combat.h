#pragma once

#include "sh2_issue.h"
#include "saturn_timing.h"

namespace p_soq { extern bool saturn_load_timing; }

namespace terra_timing {

// The Rev A combat dispatcher and display wait share one CPU clock.
// Nested translated routines inherit it. Stage loading keeps its own timing.
inline bool issuing_combat_work = false;

class SaturnCombatWork {
    bool master, previous;
  public:
    SaturnCombatWork(const SH2Context& cpu, bool active) : master(!cpu.cpu), previous(issuing_combat_work) {
        if (master) issuing_combat_work = active;
    }
    ~SaturnCombatWork() {
        if (master) issuing_combat_work = previous;
    }
};

inline bool saturn_combat_issue(const SH2Context& cpu) {
    if (!combat_active || cpu.cpu || !p_soq::saturn_load_timing) return false;
    const auto scene = ld16(0x0608ffb8u);
    return (issuing_combat_work && scene == 0x0602) || ending_page(scene) ||
           leaving_initials(scene) || rankings_page(scene);
}

// Rev A flashes PRESS START from the free-running VBlank count. The
// skipped BIOS boot and the display wait leave different phases at the
// three entries to the ranking screen. Adjust only the two display reads
// (refresh cadence and visibility), leaving the guest clock intact.
inline uint32_t ranking_prompt_clock(uint32_t counter) {
    if (!p_soq::saturn_load_timing || !rankings_page(ld16(0x0608ffb8u))) return counter;
    if (ld32(0x06090114u) == 6) return counter + 245;  // all stages cleared
    // The demo goes directly to the table without losing a ship. After a
    // game over the counter trails by 243 fields. Both paths draw one
    // field before the read made by the original ranking dispatcher.
    return ld16(0x060c5b1eu) ? counter + 242 : counter - 1;
}

} // namespace terra_timing
