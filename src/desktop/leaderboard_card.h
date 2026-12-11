#pragma once
#include "score_notice.h"
#include <array>

namespace score_notice {
// The printable 8x8 HUD tiles come from the player's game, never the package.
using HudFont = std::array<uint8_t, 95 * 32>;
inline constexpr uint32_t font_crc = 0x17b62c08;
inline constexpr int card_height = 46;
inline constexpr int advance(char c) { return c == ',' || c == '.' || c == ' ' ? 4 : 8; }
inline int text_width(std::string_view value) {
    int width = 0;
    for (char c : value) width += advance(c);
    return width;
}
inline int card_width(const Presentation& result) {
    // Keep normal seven- and eight-digit scores at double size, in whole pixels.
    return std::clamp(2 * text_width(result.number) + 16, 120, 160);
}

// Stock NBG3 text ramp (0x6c0) and the warm highlights from bank 0x6b0.
// Retain their unfaded colours when the playfield fades between scenes.
inline constexpr uint32_t hud_ink[] = {
    0x282828, 0x000000, 0x000818, 0x001030, 0x001848, 0x002060, 0x0000f8, 0x00f800,
    0x88b0f8, 0x98b8f8, 0xb0c8f8, 0xc8d8f8, 0xe0e8f8, 0xf8f8f8, 0xe0e0f8, 0xf8f8f8
};
inline constexpr uint32_t warm[] = {0xf87000, 0xf89800, 0xf8c000, 0xf8e040, 0xf8f8b8, 0xf8f8f8};

inline std::string placement_line(const Presentation& result) {
    std::string line = !result.rank.empty() && result.rank.front() == '#' ? "EST. " : "";
    line += result.rank;
    if (!result.details.empty() && line.size() + 1 + result.details.size() <= 13)
        line += " " + std::string(result.details);
    return line;
}

inline constexpr int compact_height = 30;
inline int compact_width(const Presentation& result) {
    return 8 + std::max({text_width(result.heading), text_width(result.number),
                         text_width(placement_line(result))});
}

template<class Fill>
inline void draw_card(const Presentation& result, const HudFont& font, Fill fill, bool compact = false) {
    const int width = compact ? compact_width(result) : card_width(result);
    const int height = compact ? compact_height : card_height;
    fill(0, 0, width, height, hud_ink[1]);
    fill(1, 1, width - 2, height - 2, hud_ink[5]);
    fill(2, 2, width - 4, height - 4, hud_ink[2]);
    for (int x : {1, width - 9}) for (int y : {1, height - 2})
        fill(x, y, 8, 1, hud_ink[8]);

    auto row = [&](std::string_view value, int center, int scale, bool gold) {
        const int pixels = text_width(value);
        if (pixels * scale > width - 8) scale = 1;
        if (pixels > width - 8) return;
        int left = (width - pixels * scale) / 2;
        for (char c : value) {
            if (c < ' ' || c > '~') return;
            const auto* tile = font.data() + (c - ' ') * 32;
            for (int y = 0; y < 8; ++y) for (int x = 0; x < advance(c); ++x) {
                const auto packed = tile[y*4 + x/2];
                const unsigned ink = (x & 1 ? packed : packed >> 4) & 15;
                if (ink) fill(left + x*scale, center + (y-4)*scale, scale, scale,
                              gold && ink >= 8 && ink <= 13 ? warm[ink-8] : hud_ink[ink]);
            }
            left += advance(c) * scale;
        }
    };
    row(result.heading, compact ? 6 : 8, 1, true);
    row(result.number, compact ? 15 : 23, compact ? 1 : 2, false);
    row(placement_line(result), compact ? 24 : 37, 1, true);
}
}
