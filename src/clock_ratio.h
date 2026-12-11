#pragma once

#include <cstdint>
#include <limits>
#include <numeric>

namespace terra_clock {
// Floor(value * Numerator / Denominator) for the fixed clock ratios. Split
// the remainder when its product would exceed 64 bits on a long-running game.
template<uint32_t Numerator, uint64_t Denominator>
constexpr uint64_t scale(uint64_t value) {
    static_assert(Numerator && Denominator);
    constexpr auto common = std::gcd(uint64_t(Numerator), Denominator);
    constexpr auto mul = Numerator / common;
    constexpr auto div = Denominator / common;
    const uint64_t whole = (value / div) * mul;
    const uint64_t rest = value % div;
    if constexpr (div <= std::numeric_limits<uint64_t>::max() / mul) {
        return whole + rest * mul / div;
    } else {
        static_assert(div <= std::numeric_limits<uint64_t>::max() / 131072);
        const uint64_t high = rest * (mul >> 16);
        return whole + ((high / div) << 16) + (((high % div) << 16) + rest * (mul & 0xffff)) / div;
    }
}
} // namespace terra_clock
