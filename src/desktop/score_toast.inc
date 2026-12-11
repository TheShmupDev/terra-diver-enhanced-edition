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

static void draw_toast(score_notice::Presentation notice, score_notice::Icon icon = score_notice::Icon::None) {
    if (g_out_w <= 0 || g_out_h <= 0) return;
    const float u = std::min(g_out_w / 540.f, g_out_h / 540.f);
    const auto picture = picture_rect(picture_layout(g_out_w, g_out_h, std::max(1, g_tex_w),
                                                       std::max(1, g_tex_h), bios_pal(), picture_scale).display);
    const float side = g_out_w - (picture.x + picture.w);
    // A 3:2 screen still has room for the heading. Keep the insets small
    // there and on 16:10, reserving the overlay for near-4:3 windows.
    const bool beside = side >= 44 * u;
    const float margin = std::round(beside ? std::min(5 * u, .035f * side) : 5 * u);
    const float pad = std::round(beside ? std::min(6 * u, .04f * side) : 6 * u);
    const float width = std::min(300 * u, (beside ? side : float(g_out_w)) - 2 * margin);
    const float content = width - 2 * pad;
    const float cell = std::max(1.f, std::floor(std::min(16 * u, content / notice.heading.size())));
    float body_size = std::min(22 * u, content / 3.f);
    // Keep ordinary words intact in narrow side bars. Long paths or IDs can
    // still wrap without forcing the entire message into tiny lettering.
    for (auto words = notice.details; !words.empty();) {
        const auto end = words.find_first_of(" \n\t");
        const auto word = words.substr(0, end);
        if (!word.empty() && word.size() <= 16) {
            const float measured = ui_text_width(body_size, std::string(word), true);
            if (measured > content) body_size *= .99f * content / measured;
        }
        if (end == words.npos) break;
        words.remove_prefix(end + 1);
    }
    const float rank_size = notice.number.empty() ? 0 : std::floor(std::min(36 * u, 1.4f * content / notice.number.size()));
    const float icon_size = std::round(cell * 1.4f);
    const bool with_icon = icon != score_notice::Icon::None && content - icon_size - pad >= 8 * 8;
    const float icon_space = with_icon ? icon_size + pad : 0;
    const float title_size = std::max(1.f, std::floor(std::min(cell, (content - icon_space) / notice.heading.size())));
    const float header_height = 2 * pad + std::max(title_size, with_icon ? icon_size : 0.f);
    float body_y, height, line_height;
    std::vector<std::string> lines;
    for (;;) {
        lines = score_notice::wrap_lines(notice.details, content, [&](std::string_view glyph) {
            return ui_text_width(body_size, std::string(glyph), true);
        });
        line_height = std::ceil(body_size * 1.15f);
        body_y = header_height + pad + rank_size + (rank_size && !lines.empty() ? pad : 0);
        height = body_y + line_height * lines.size() + pad;
        if (height <= g_out_h - 2 * margin || body_size <= 6) break;
        body_size *= .85f;
    }
    const float x = std::round(g_out_w - width - margin);
    const float y = std::max(0.f, std::round(g_out_h - height - margin));
    using namespace pause_theme;
    ui_fill_rounded({x, y, width, height}, 0, panel);
    ui_fill_rounded({x, y, width, header_height}, 0, header);
    ui_fill_rounded({x, y, width, std::max(1.f, std::round(u * 2))}, 0, ember);
    auto hud_label = [&](float left, float top, float size, const std::string& s, SDL_FColor color) {
        const float advance = std::min(size, (x + width - pad - left) / s.size());
        if (hud_text::draw(s, left, top, size, color, advance)) return;
        // The launcher can send a notice before the game loads its HUD.
        const float px = size * 1.4f;
        const float fit = std::min(1.f, (x + width - pad - left) / std::max(1.f, ui_text_width(px, s, true)));
        ui_text(left, top + size / 2, px * fit, s, color, true, UiAlign::Left);
    };
    if (with_icon) {
        SDL_SetRenderDrawColorFloat(g_ren, gold.r, gold.g, gold.b, 1);
        score_notice::draw(icon, x + pad, y + pad, icon_size, [](float px, float py, float w, float h) {
            const SDL_FRect rect{px, py, w, h};
            SDL_RenderFillRect(g_ren, &rect);
        });
    }
    hud_label(x + pad + icon_space, y + std::round((header_height - title_size) / 2), title_size,
              std::string(notice.heading), gold);
    if (!notice.number.empty()) hud_label(x + pad, y + header_height + pad, rank_size, std::string(notice.number), highlight);
    for (size_t i = 0; i < lines.size(); ++i) {
        float left = x + pad;
        const float center = y + body_y + (i + .5f) * line_height;
        score_notice::colored_numbers(lines[i], [&](std::string_view span, bool numeric) {
            const std::string run(span);
            ui_text(left, center, body_size, run, numeric ? highlight : ink, true, UiAlign::Left);
            left += ui_text_width(body_size, run, true);
        });
    }
}
} // namespace terra_scores
