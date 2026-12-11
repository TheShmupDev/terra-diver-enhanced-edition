#include "hud_text.inc"
#include <optional>

namespace terra_scores {
// This pass runs on the presentation copy, before CRT filtering and scaling.
static void draw_score(terra_native_overlay::Raster& raster, int width, int height,
                       score_notice::Icon icon, std::string_view text) {
    const auto* font = hud_text::original_font();
    if (!font) return;
    const auto card = score_notice::present(icon, text);
    const int sx = width >= 640 ? 2 : 1, sy = height >= 384 ? 2 : 1;
    const int left = width / sx - score_notice::card_width(card) - 8;
    const int top = height / sy - score_notice::card_height - 20;
    if (left < 0 || top < 0) return;
    score_notice::draw_card(card, *font, [&](int x, int y, int w, int h, uint32_t rgb) {
        raster.rect((left+x)*sx, (top+y)*sy, (left+x+w)*sx, (top+y+h)*sy,
                    {Uint8(rgb >> 16), Uint8(rgb >> 8), Uint8(rgb), 255});
    });
}
} // namespace terra_scores
