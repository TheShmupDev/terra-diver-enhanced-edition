#pragma once
#include "stv/enhanced.h"

namespace saturn_bombs {
inline constexpr char key[] = "saturn_bomb_fixes";
inline constexpr char label[] = "Saturn bomb fixes";
inline constexpr uint32_t stock_address = 0x060c55ae;

inline void collect_surplus(uint32_t address, uint32_t& stock) {
    if (!enhanced::extend_stock || stock <= 9) return;
    stock = 9;
    auto& count = enhanced::reserve[address - stock_address];
    if (count != UINT32_MAX) ++count;
}

inline bool spend_reserve(uint32_t address) {
    if (!enhanced::extend_stock) return false;
    auto& count = enhanced::reserve[address - stock_address];
    if (!count) return false;
    --count;
    return true;
}

inline void reset_reserve(uint32_t address) {
    if (enhanced::extend_stock) enhanced::reserve[address - stock_address] = 0;
}
}
