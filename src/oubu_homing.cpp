#include "oubu_homing.h"
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>

namespace {
using Vector = std::array<int32_t, 3>;
constexpr int32_t unit = 65536;

Vector vector_at(uint32_t address) {
    return {int32_t(ld32(address)), int32_t(ld32(address + 4)), int32_t(ld32(address + 8))};
}

// The PS1 SquareRoot0 and SquareRoot12 routines normalize the operand to an
// eight-bit index. Each of the 192 table entries is floor(sqrt(index) * 512).
// Truncating the index before taking the root changes subpixel velocity.
uint32_t ps_root(uint32_t value, bool fixed) {
    if (!value) return 0;
    const int leading = std::countl_zero(value) & ~1;
    const auto index = leading >= 24 ? value << (leading - 24) : value >> (24 - leading);
    const uint32_t root = uint32_t(std::sqrt(double(index) * 262144));
    if (!fixed) return (root << ((31 - leading) / 2)) >> 12;
    const int shift = (19 - leading) >> 1;
    return shift < 0 ? root >> -shift : root << shift;
}

int32_t pixel_distance(const Vector& from, const Vector& to) {
    uint32_t squared = 0;
    for (unsigned i = 0; i < 3; ++i) {
        const int32_t d = int32_t(uint32_t(to[i]) - uint32_t(from[i])) >> 16;
        squared += uint32_t(d * d);
    }
    return ps_root(squared, false);
}

// AC.BIN at 800DF850 scales absolute coordinates before doing its dot
// product. When the largest component is below one pixel it returns 7FFF0000.
int32_t fixed_length(const Vector& delta) {
    std::array<uint32_t, 3> absolute{};
    for (unsigned i = 0; i < 3; ++i)
        absolute[i] = delta[i] < 0 ? 0u - uint32_t(delta[i]) : uint32_t(delta[i]);
    const uint32_t whole = *std::max_element(absolute.begin(), absolute.end()) >> 16;
    if (!whole) return 0x7fff0000;
    uint32_t square = 0;
    for (auto value : absolute) {
        const uint32_t part = (value / whole) >> 8;
        square += part * part;
    }
    return int32_t((ps_root(square >> 4, true) << 4) * whole);
}

// Limit a displacement to a fixed-point step. AC.BIN rounds both divisions
// toward zero, first when computing the ratio, then once per coordinate.
Vector step_towards(const Vector& from, const Vector& to, int32_t step, bool add_origin) {
    Vector delta;
    for (unsigned i = 0; i < 3; ++i) delta[i] = int32_t(uint32_t(to[i]) - uint32_t(from[i]));
    const int32_t ratio = int32_t(int64_t(fixed_length(delta)) * unit / step);
    for (unsigned i = 0; i < 3; ++i) {
        if (ratio >= unit) delta[i] = int32_t(int64_t(delta[i]) * unit / ratio);
        if (add_origin) delta[i] = int32_t(uint32_t(delta[i]) + uint32_t(from[i]));
    }
    return delta;
}
}

void terra_oubu_homing(SH2Context& cpu, SH2Func sega_tracking) {
    const uint32_t shot = cpu.r[4], target = cpu.r[5];
    const auto position = vector_at(shot + 0x34);
    const auto velocity = vector_at(shot + 0x40);
    const auto launch = vector_at(shot + 0x4c);
    auto aim = vector_at(target + 0x34);
    const int age = int16_t(ld16(shot + 0x82) + 1);

    int distance = 0;
    if (age == 1) {
        aim = launch;
        distance = pixel_distance(position, aim);
    } else if (age < 150) {
        if (age < 30) {
            const int weight = (age * unit / 30) >> 8;
            for (unsigned i = 0; i < 3; ++i)
                aim[i] = int32_t(uint32_t(launch[i]) +
                                 uint32_t(int32_t(uint32_t(aim[i]) - uint32_t(launch[i])) >> 8) * uint32_t(weight));
        }
        distance = pixel_distance(position, aim);
        if (age < 90) {
            const int lead = (std::clamp(distance, 16, age < 30 ? 127 : 96) - 16) * 128;
            const auto target_velocity = vector_at(target + 0x40);
            for (unsigned i = 0; i < 3; ++i)
                aim[i] = int32_t(uint32_t(aim[i]) + uint32_t(std::min(target_velocity[i], 2 * unit) >> 8) * uint32_t(lead));
        }
    }
    // At ages 90–149 AC.BIN shifts the integer lead factor right by eight,
    // leaving zero. From age 150 it uses the target directly and returns zero.
    // The first call adds the integer distance bonus directly to a 16.16
    // speed. Later calls shift the distance before dividing.
    const int speed = age == 1 ? 6 * unit + distance / 10 :
                      distance <= 32 ? 0x93333 : 6 * unit + int32_t(int64_t(distance) * unit / 10);
    const auto desired = step_towards(position, aim, speed, false);
    const auto result = step_towards(velocity, desired, 4 * unit, true);

    // Keep the translated call's cycle charges, stack writes and age counter.
    sega_tracking(cpu);
    for (unsigned i = 0; i < 3; ++i) st32(shot + 0x40 + 4 * i, uint32_t(result[i]));
    cpu.r[0] = uint16_t(distance);
}
