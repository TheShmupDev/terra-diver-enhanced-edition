#pragma once

#include <cstdint>

namespace vdp1_colour {

// Direct-colour texture words use their high two bits to select transparency,
// end code, or colour. SPD and ECD can disable the first two tests separately.
constexpr bool transparent_direct(uint16_t word) { return word < 0x4000; }
constexpr bool end_direct(uint16_t word) { return (word & 0xc000) == 0x4000; }

constexpr uint16_t half(uint16_t word) {
    return (word & 0x8000) | ((word >> 1) & 0x3def);
}

// Shading has already been applied to the foreground. Only the destination
// MSB selects RGB blending. The foreground can also contain a palette index.
constexpr uint16_t composite(uint16_t foreground, uint16_t background, unsigned mode) {
    switch (mode & 3) {
    case 1:
        if (mode & 4) return 0;
        return (background & 0x8000) ? half(background) : background;
    case 2:
        return half(foreground);
    case 3:
        if (background & 0x8000)
            return uint16_t((uint32_t(foreground) + background - ((foreground ^ background) & 0x8421)) >> 1);
        return foreground;
    default:
        return foreground;
    }
}
} // namespace vdp1_colour
