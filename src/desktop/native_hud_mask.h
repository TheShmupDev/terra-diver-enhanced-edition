#pragma once
#include <cstddef>
#include <cstdint>
#include <array>
#include "hud_stock_text.h"

namespace terra_native_hud {
// Native plane coverage is 0/1. Rank and Next Extend paint onto the
// presentation frame before stock text removal and own their ink pixels.
inline constexpr uint8_t readout_ink = 2;
inline bool world_overlays_requested;
inline int mask_width, mask_height;
inline std::array<uint8_t, 704*512> cover;

inline uint8_t* begin_scanout(int w, int h, bool first_span) {
    if (!world_overlays_requested && !terra_hud_stock::request_credits && !terra_hud_stock::request_prompt) { mask_width = mask_height = 0; return nullptr; }
    if (!first_span && (mask_width != w || mask_height != h)) return nullptr;
    if (first_span) {
        if (w <= 0 || h <= 0 || std::size_t(w)*h > cover.size()) {
            mask_width = mask_height = 0;
            return nullptr;
        }
        mask_width = w; mask_height = h;
    }
    return cover.data();
}
inline uint8_t* mask(int w, int h) {
    return w == mask_width && h == mask_height ? cover.data() : nullptr;
}
} // namespace terra_native_hud
