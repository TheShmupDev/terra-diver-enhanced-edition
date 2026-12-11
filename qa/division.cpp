// Regression cases observed on the Rev A disc and divider edge cases checked
// against the pinned Beetle Saturn SH7095 implementation.
#include "../src/division.h"
#include <cstdio>

static_assert(terra_divide_ready(100, 103, true, false) == 139);
static_assert(terra_divide_ready(100, 103, true, true) == 106);
static_assert(terra_divide_ready(100, 103, false, false) == 143);
static_assert(terra_divide_ready(100, 103, false, true) == 111);

struct Vector {
    uint32_t high, low, divisor;
    bool wide, interrupt;
    uint32_t quotient, remainder;
    bool overflow;
};

int main() {
    const Vector cases[] = {
        {0x00000001, 0x00000000, 0x00000000, true, false, 0x7fffffff, 0x00000008, true},
        {0x00000189, 0x47d00000, 0x00000200, true, false, 0x7fffffff, 0x0000004a, true},
        {0x0000013f, 0xe3db0000, 0x00000200, true, false, 0x7fffffff, 0xfffffdff, true},
        {0x80000000, 0x00000000, 0xffffffff, true, false, 0x7fffffff, 0x0000000a, true},
        {0xffffffff, 0x80000000, 0xffffffff, true, false, 0x80000000, 0x00000000, false},
        {0xffffffff, 0x80000000, 0x00000001, true, false, 0x80000000, 0xfffffffe, true},
        {0x00000001, 0x00000000, 0x00000000, true, true, 0x00000007, 0x00000008, true},
        {0x80000000, 0x00000000, 0xffffffff, true, true, 0x00000004, 0x0000000a, true},
        {0x00000000, 0xc0000001, 0x00000000, false, true, 0x00000008, 0xfffffffe, true},
        {0x00000000, 0x80000000, 0xffffffff, false, false, 0x80000000, 0x00000000, false},
        {0x00000000, 0x00000065, 0x00000009, false, false, 0x0000000b, 0x00000002, false},
        {0xffffffff, 0xfffffff6, 0x00000003, true, false, 0xfffffffd, 0xffffffff, false},
    };
    for (const auto& value : cases) {
        const auto result = terra_divide(value.high, value.low, int32_t(value.divisor),
                                         value.wide, value.interrupt);
        if (result.quotient != value.quotient || result.remainder != value.remainder ||
            result.overflow != value.overflow) {
            std::fprintf(stderr, "Division mismatch for %08x:%08x / %08x\n",
                         value.high, value.low, value.divisor);
            return 1;
        }
    }
    return 0;
}
