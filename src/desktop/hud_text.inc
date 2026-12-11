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
} // namespace hud_text
