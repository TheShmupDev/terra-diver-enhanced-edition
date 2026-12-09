#pragma once

#include <cstddef>
#include <cstdint>
#include <cstdio>

namespace terra_point_display {
inline constexpr char base_key[] = "show_enemy_base_points";
inline constexpr char awarded_key[] = "show_enemy_awarded_points";
inline constexpr char pickup_key[] = "show_pickup_points";
inline constexpr char pickup_label[] = "Pickup points";
inline constexpr char base_label[] = "Enemy base points";
inline constexpr char awarded_label[] = "Points earned on defeat";
// The numerator/denominator describe the verified native branch, not an
// inferred ratio of displayed scores. Omitting a factor is intentional.
inline int point_label(char* out, std::size_t size, uint32_t value, bool award,
                       unsigned numerator = 0, unsigned denominator = 0) {
    if (!award) return std::snprintf(out, size, "%u", value);
    if (!numerator || !denominator) return std::snprintf(out, size, "+%u", value);
    if (denominator == 1)
        return std::snprintf(out, size, "+%u (%u)", value, numerator);
    return std::snprintf(out, size, "+%u (%u/%u)", value, numerator, denominator);
}

// One gentle, local highlight at birth. The glyph is always opaque and
// readable; there is no repeated flashing or guest palette change.
inline constexpr float award_pulse(uint32_t age) {
    constexpr uint32_t peak = 3, steady = 14;
    if (age < peak) return .35f + .65f * float(age) / float(peak);
    if (age >= steady) return 0.f;
    const float tail = float(steady - age) / float(steady - peak);
    return tail * tail;
}

struct InkRGB { float r, g, b; };
inline constexpr InkRGB award_ink(uint32_t rgb, float pulse) {
    // Keep the native tile's tonal detail and dark outline, but give only
    // earned points a seafoam accent, distinct from other native HUD text.
    const float tone = (54 * ((rgb >> 16) & 255) + 183 * ((rgb >> 8) & 255)
                       + 19 * (rgb & 255)) / (256.f * 255.f);
    return {tone * (.40f + .18f * pulse),
            tone * (.87f + .13f * pulse),
            tone * (.77f + .18f * pulse)};
}

// Four compact 8x8 fallback glyphs. Only punctuation can use these marks;
// the score digits always come from the active native HUD.
inline constexpr char punctuation[] = "+()/";
inline constexpr uint8_t fallback[][8] = {
    {0, 0, 0x10, 0x10, 0x78, 0x10, 0x10, 0},
    {0, 0x08, 0x10, 0x10, 0x10, 0x10, 0x08, 0},
    {0, 0x20, 0x10, 0x10, 0x10, 0x10, 0x20, 0},
    {0, 0x04, 0x08, 0x08, 0x10, 0x20, 0x20, 0},
};
} // namespace terra_point_display
