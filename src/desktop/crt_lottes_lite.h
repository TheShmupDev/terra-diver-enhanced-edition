#pragma once
// Specialize the public-domain CRTS_2_TAP algorithm to a flat presentation.
// Timothy Lottes, via libretro/glsl-shaders (see licenses/CRT-filters.txt).
#include "crt_sampling.h"
#include <numbers>

namespace crt::lite {
inline constexpr float thin = .75f, mask_dark = .50f;
inline constexpr float mid_in = .18f;
inline constexpr float mid_out = mid_in / ((1.5f - thin) * (.75f + .25f * mask_dark));
inline constexpr float tone_y = (mid_out - mid_in) / ((1 - mid_in) * mid_out);
inline constexpr float tone_z = 1.f - tone_y;

inline float linearize(int i) {
    const float c = float(i) / 255;
    return c <= .04045f ? c / 12.92f : std::pow((c + .055f) / 1.055f, 2.4f);
}

inline Sample column(int x, int out, int in) {
    auto s = sample(float((x + .5) * in / out - .5), in);
    const float t = s.fraction;
    s.fraction = t * t * t * (t * (t * 6.f - 15.f) + 10.f);
    return s;
}

struct Row {
    int a, b;
    float weight_a, weight_b;
};
inline Row row(int y, int out, int in) {
    const auto s = sample(float((y + .5) * in / out - .5), in);
    const auto beam = [](float d) {
        return .5f + .5f * std::cos(std::min(.5f, d * thin) * (2.f * std::numbers::pi_v<float>));
    };
    return {s.a, s.b, beam(s.fraction), beam(1.f - s.fraction)};
}

inline int stripe(int x) { return (x % 3 + 3) % 3; }
inline RGB grille(int phase) {
    return {phase == 0 ? mask_dark : 1.f, phase == 1 ? mask_dark : 1.f, phase == 2 ? mask_dark : 1.f};
}
inline RGB tone(RGB rgb) {
    return rgb * (1.f / (std::max({rgb.r, rgb.g, rgb.b}) * tone_y + tone_z));
}
}
