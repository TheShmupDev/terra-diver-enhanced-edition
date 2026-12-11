#pragma once
#include <cstdint>
#include <limits>

struct TerraDivision {
    uint32_t quotient;
    uint32_t remainder;
    bool overflow;
};

// On the SH-2 the wide divider starts at issue, the narrow one at the
// register write. Overflow finishes early, even if DVCR.OVF was already set.
constexpr uint64_t terra_divide_ready(uint64_t issue, uint64_t memory, bool wide, bool overflow) {
    return wide ? issue + (overflow ? 6 : 39) : memory + (overflow ? 8 : 40);
}

// On overflow the SH-2 stops after the first three non-restoring division
// steps. DVDNTH exposes that partial remainder even when DVDNT saturates.
inline TerraDivision terra_divide(uint32_t high, uint32_t low, int32_t divisor,
                                 bool wide, bool overflow_interrupt) {
    const int64_t dividend = wide ? int64_t(int32_t(high)) * 0x100000000LL + low : int32_t(low);
    if (divisor && !(dividend == std::numeric_limits<int64_t>::min() && divisor == -1)) {
        const int64_t quotient = dividend / divisor;
        const int64_t remainder = dividend % divisor;
        // The divider accepts the exact +2^31 boundary with a negative divisor.
        if (!wide || (quotient >= -INT32_MAX && quotient <= INT32_MAX) ||
            (quotient == 0x80000000LL && divisor < 0 && remainder == 0))
            return {uint32_t(quotient), uint32_t(remainder), false};
    }

    const bool negative = (dividend < 0) != (divisor < 0);
    uint32_t quotient = negative ? 0x80000000u : 0x7fffffffu;
    uint32_t remainder;
    if (wide) {
        uint64_t partial = uint64_t(dividend);
        const uint64_t divisor_word = uint64_t(uint32_t(divisor)) << 32;
        bool residual_negative = dividend < 0;
        for (unsigned step = 0; step < 3; ++step) {
            const bool subtract = residual_negative == (divisor < 0);
            partial = subtract ? partial - divisor_word : partial + divisor_word;
            residual_negative = bool(partial >> 63);
            const bool digit = residual_negative == (divisor < 0);
            partial = (partial << 1) | uint64_t(digit);
        }
        remainder = uint32_t(partial >> 32);
        if (overflow_interrupt) quotient = uint32_t(partial);
    } else {
        remainder = uint32_t(int32_t(low) >> 29);
        if (overflow_interrupt) quotient = (low << 3) | (int32_t(low) < 0 ? 0u : 7u);
    }
    return {quotient, remainder, true};
}
