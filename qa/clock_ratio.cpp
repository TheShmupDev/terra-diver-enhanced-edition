#include "../src/clock_ratio.h"
#include <array>
#include <cassert>
#include <cstdint>
#include <limits>

// The previous runtime implementation, also available on compilers that
// have no native 128-bit integers. Exercise the specialized paths against it.
static uint64_t previous_scale(uint64_t a, uint32_t b, uint64_t c) {
    const uint64_t quotient = a / c, remainder = a % c;
    const uint64_t high = remainder * (b >> 16);
    return quotient * b + ((high / c) << 16) + (((high % c) << 16) + remainder * (b & 0xffff)) / c;
}

template<uint32_t Num, uint64_t Den>
void check_ratio() {
    auto check = [](uint64_t value) {
        const auto reference = previous_scale(value, Num, Den);
#ifdef __SIZEOF_INT128__
        assert(reference == static_cast<uint64_t>(static_cast<__uint128_t>(value) * Num / Den));
#endif
        assert((terra_clock::scale<Num, Den>(value) == reference));
    };
    const uint64_t maximum = std::numeric_limits<uint64_t>::max();
    for (uint64_t centre : std::array<uint64_t, 7>{1, Den, Den * 2, 44100, 1000000000, maximum / Num, maximum - 1}) {
        check(centre - 1); check(centre); check(centre + 1);
    }
    uint64_t value = 1;
    for (int i = 0; i < 100000; ++i) {
        value = value * 6364136223846793005ull + 1;
        check(value);
    }
}
int main() {
    check_ratio<1746818182, 65000000000ull>(); check_ratio<1746818182, 61000000000ull>();
    check_ratio<1734687500, 65000000000ull>(); check_ratio<1734687500, 61000000000ull>();
    check_ratio<1000000000, 1746818182>(); check_ratio<1000000000, 1734687500>();
    check_ratio<11289600, 1000000000>();
}
