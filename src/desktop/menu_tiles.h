#pragma once
#include "leaderboard_card.h"
#include <SDL3/SDL.h>

namespace menu_tiles {
using Ship = std::array<uint8_t, 32>;
inline constexpr uint32_t ship_crc = 0x22ed5bf2;

// Before import or during BIOS startup the game tiles aren't available yet.
// Rasterize SDL's built-in 8x8 alphabet once with the same highlight ramp.
inline const score_notice::HudFont& startup_font() {
    static const auto startup = [] {
        score_notice::HudFont font{};
        auto* surface = SDL_CreateSurface(95*8, 8, SDL_PIXELFORMAT_ARGB8888);
        if (!surface) return font;
        if (auto* renderer = SDL_CreateSoftwareRenderer(surface)) {
            SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
            SDL_RenderClear(renderer);
            SDL_SetRenderDrawColor(renderer, 255, 255, 255, 255);
            for (int i = 0; i < 95; ++i) {
                const char glyph[] = {char(i + 32), 0};
                SDL_RenderDebugText(renderer, float(i*8), 0, glyph);
            }
            SDL_FlushRenderer(renderer);
            for (int y = 0; y < 8; ++y) {
                const auto* line = reinterpret_cast<const Uint32*>(static_cast<Uint8*>(surface->pixels) + y*surface->pitch);
                for (int x = 0; x < 95*8; ++x)
                    if (line[x] & 255) font[(x/8)*32 + y*4 + (x%8)/2] |= (13 - y*5/7) << ((x&1) ? 0 : 4);
            }
            SDL_DestroyRenderer(renderer);
        }
        SDL_DestroySurface(surface);
        return font;
    }();
    return startup;
}

template<class Pixel>
inline void draw_tile(const uint8_t* tile, int width, bool gold, Pixel pixel) {
    for (int y = 0; y < 8; ++y) for (int x = 0; x < width; ++x) {
        const int i = (tile[y*4 + x/2] >> (x&1 ? 0 : 4)) & 15;
        if (i) pixel(x, y, gold && i >= 8 && i <= 13 ? score_notice::warm[i-8] : score_notice::hud_ink[i]);
    }
}
}
