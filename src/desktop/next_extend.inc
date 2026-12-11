// Overlay after raw captures/replays, using the game's own 8x8 HUD font
// and its palette. Use the native HUD slots while preserving stock readouts.
#include "next_extend.h"

static std::array<uint32_t, 23 * 8 * 8 * 4> extend_underlay;
static int extend_pitch, extend_rows, extend_x, extend_y, extend_frame_width, extend_frame_height;

static void restore_next_extend(Frame& picture) {
    if (extend_pitch && picture.w == extend_frame_width && picture.h == extend_frame_height)
        for (int y = 0; y < extend_rows; ++y)
            std::copy_n(extend_underlay.data() + y * extend_pitch, extend_pitch,
                        picture.px.data() + (extend_y + y) * picture.w + extend_x);
    extend_pitch = 0;
}

static void paint_next_extend(Frame& picture) {
    const auto position = hud_layout().visible(terra_hud::Item::Extend);
    if (position == terra_extend::Position::Off) return;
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
    const auto length = std::snprintf(label, sizeof label, "EXT %u", unsigned(threshold));
    const int sx = picture.w >= 640 ? 2 : 1, sy = picture.h >= 384 ? 2 : 1;
    if (length <= 0 || size_t(length) >= sizeof label) return;
    const auto [left, top] = terra_hud::extend_origin(position, picture.w / sx, picture.h / sy, length * 8,
        hud_layout().center_width(terra_hud::Position::BottomCenter), hud_layout().center_width(terra_hud::Position::TopCenter));
    if (left < 0 || top < 0 || (left + length * 8) * sx > picture.w || (top + 8) * sy > picture.h) return;
    extend_pitch = length * 8 * sx;
    extend_rows = 8 * sy;
    extend_x = left * sx;
    extend_y = top * sy;
    extend_frame_width = picture.w;
    extend_frame_height = picture.h;
    for (int y = 0; y < extend_rows; ++y)
        std::copy_n(picture.px.data() + (extend_y + y) * picture.w + extend_x, extend_pitch,
                    extend_underlay.data() + y * extend_pitch);
    for (int i = 0; i < length; ++i) {
        const auto* tile = g_vdp2_vram + 0x74000 + unsigned(label[i]) * 32;
        for (int y = 0; y < 8; ++y) {
            for (int x = 0; x < 8; ++x) {
                const unsigned packed = tile[y * 4 + x / 2];
                const unsigned ink = (x & 1 ? packed : packed >> 4) & 15;
                if (!ink) continue;
                const int at = (top + y) * sy * picture.w + (left + i * 8 + x) * sx;
                for (int row = 0; row < sy; ++row) {
                    std::fill_n(picture.px.data() + at + row * picture.w, sx, palette[ink]);
                    if (auto* cover = terra_native_hud::mask(picture.w, picture.h))
                        std::fill_n(cover + at + row * picture.w, sx, terra_native_hud::readout_ink);
                }
            }
        }
    }
}

// Fresh guest fields are copied after capture, with neither optional display yet present.
void terra_next_extend_field(Frame& picture) {
    extend_pitch = 0;
    paint_next_extend(picture);
}
