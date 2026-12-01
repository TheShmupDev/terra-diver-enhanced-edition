// Routine-only targets link the SDK's stub machine. A device interrupt or
// timed peripheral transfer would require the real machine target.
#include "saturn/sh2.h"
#include <cstdlib>

namespace p_soq { bool saturn_load_timing = true; }
uint64_t onchip_phi_ns(uint64_t) { std::abort(); }
void saturn_check_load_dma(SH2Context&) { std::abort(); }
void saturn_check_combat_interrupt(SH2Context&) { std::abort(); }
void stv_check_interrupt(SH2Context&) { std::abort(); }
void stv_firmware_clock(SH2Context&) { std::abort(); }
