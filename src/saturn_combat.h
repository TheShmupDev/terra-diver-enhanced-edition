#pragma once

#include "sh2_issue.h"

namespace p_soq { extern bool saturn_load_timing; }

namespace terra_timing {

// Rev A calls the object update, geometry and sprite submission routines
// from the combat dispatcher. Its display wait and stage loader have their
// own clocks. Nested translated routines inherit the caller's timing.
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
    return issuing_combat_work && combat_active && !cpu.cpu && p_soq::saturn_load_timing &&
           ld16(0x0608ffb8u) == 0x0602;
}

} // namespace terra_timing
