// Overlay after raw captures/replays, using the game's own 8x8 HUD font
// and its palette. Draw a row above the bottom rank graph on the playfield.
#include "next_extend.h"

void terra_next_extend_field(Frame& picture) {
    if (!g_settings.flag("display", "next_extend")) return;
#ifdef TERRA_STV
    constexpr bool arcade_mode = true;
#else
    constexpr bool arcade_mode = false;
#endif
    const auto threshold = terra_extend::observe(arcade_mode,
        [](uint32_t address) { return ld16(address); },
        [](uint32_t address) { return ld32(address); });
    if (!threshold || picture.w < 256 || picture.h < 192) return;

    uint32_t palette[16];
    if (!vdp2_rank_palette(false, palette)) return;

    char label[23];
    const auto length = std::snprintf(label, sizeof label, "EXTEND %u", unsigned(threshold));
    const int sx = picture.w >= 640 ? 2 : 1, sy = picture.h >= 384 ? 2 : 1;
    const int left = (picture.w / sx - length * 8) / 2;
    const int top = picture.h / sy - 24;
    for (int i = 0; i < length; ++i) {
        const auto* tile = g_vdp2_vram + 0x74000 + unsigned(label[i]) * 32;
        for (int y = 0; y < 8; ++y) {
            for (int x = 0; x < 8; ++x) {
                const unsigned packed = tile[y * 4 + x / 2];
                const unsigned ink = (x & 1 ? packed : packed >> 4) & 15;
                if (!ink) continue;
                const int at = (top + y) * sy * picture.w + (left + i * 8 + x) * sx;
                for (int row = 0; row < sy; ++row)
                    std::fill_n(picture.px.data() + at + row * picture.w, sx, palette[ink]);
            }
        }
    }
}
