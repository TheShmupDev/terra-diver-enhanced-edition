#pragma once

// Saturn and ST-V load the same printable HUD tiles at 0x74000.
// Cache the original tiles while they are resident so labels survive scene changes.
#include "leaderboard_card.h"
namespace hud_text {
static const score_notice::HudFont* original_font() {
    static score_notice::HudFont font;
    static bool ready = false;
    if (!ready) {
        const auto* tiles = g_vdp2_vram + 0x74000 + ' ' * 32;
        if (sh2_crc32(tiles, font.size()) != score_notice::font_crc) return nullptr;
        std::copy_n(tiles, font.size(), font.begin());
        ready = true;
    }
    return &font;
}

static SDL_Texture* font_atlas() {
    static SDL_Texture* atlas = nullptr;
    if (atlas) return atlas;
    constexpr int count = 95;
    const auto* font = original_font();
    if (!font) return nullptr;
    const auto* tiles = font->data();

    constexpr uint8_t shade[] = {0, 64, 59, 53, 47, 41, 0, 0, 192, 207, 222, 235, 246, 255, 0, 0};
    std::array<Uint32, 8 * 8 * count> pixels{};
    for (int ch = 0; ch < count; ++ch) {
        for (int y = 0; y < 8; ++y) {
            for (int x = 0; x < 8; ++x) {
                const auto packed = tiles[ch * 32 + y * 4 + x / 2];
                const auto ink = (x & 1 ? packed : packed >> 4) & 15;
                if (ink) pixels[y * 8 * count + ch * 8 + x] = 0xff000000u | shade[ink] * 0x010101u;
            }
        }
    }
    SDL_Texture* texture = SDL_CreateTexture(g_ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, 8 * count, 8);
    if (!texture) return nullptr;
    if (!SDL_UpdateTexture(texture, nullptr, pixels.data(), 8 * count * sizeof(Uint32)) ||
        !SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_BLEND) || !SDL_SetTextureScaleMode(texture, SDL_SCALEMODE_NEAREST)) {
        SDL_DestroyTexture(texture);
        return nullptr;
    }
    return atlas = texture;
}

static bool draw(std::string_view label, float left, float top, float cell, SDL_FColor color, float advance = 0) {
    if (advance <= 0) advance = cell;
    SDL_Texture* font = font_atlas();
    if (!font) return false;
    SDL_SetTextureColorModFloat(font, color.r, color.g, color.b);
    for (char ch : label) {
        const SDL_FRect src{float(ch - ' ') * 8, 0, 8, 8}, dst{left, top, advance, cell};
        SDL_RenderTexture(g_ren, font, &src, &dst);
        left += advance;
    }
    return true;
}
} // namespace hud_text
