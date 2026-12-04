#pragma once
#include <algorithm>
#include <cstdint>
#include "saturn/sh2.h"
uint64_t onchip_phi_ns(uint64_t);
// Fractional nanoseconds (16 bits) keep short sample copies on the SH-2 clock.
inline constexpr uint64_t stv_sample_slot = uint64_t(400) << 16;
inline uint64_t stv_sample_copy_fraction;
inline void retire_sample(SH2Context& cpu, uint64_t period) {
    auto& fraction = stv_sample_copy_fraction;
    const uint64_t total = fraction + period;
    fraction = total % stv_sample_slot;
    unsigned slots = unsigned(total / stv_sample_slot);
    while (slots) {
        const unsigned left = unsigned(std::max(cpu.budget, 0));
        if (slots < left) {
            cpu.budget -= int(slots);
            return;
        }
        slots -= left;
        cpu.budget = -1;
        sh2_poll(cpu);
    }
}
