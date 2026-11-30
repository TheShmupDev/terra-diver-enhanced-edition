// SLPS-01172 rank tables. The cabinet still owns the live rank and HUD.
#pragma once
#include <array>
#include <cstdint>

namespace stv_rank {
inline bool enabled = false;
// Eight difficulties by seven stages, eight pairs of course offsets,
// six power levels, two padding bytes and seven stage increments.
inline std::array<uint8_t, 87> tables{};
inline unsigned base(unsigned difficulty, unsigned stage, unsigned course) {
    if (difficulty >= 8 || stage >= 7 || course >= 2) return 0;
    return tables[difficulty * 7 + stage] + tables[56 + difficulty * 2 + course];
}
inline unsigned increase(unsigned stage) { return stage < 7 ? tables[80 + stage] : 0; }
}
