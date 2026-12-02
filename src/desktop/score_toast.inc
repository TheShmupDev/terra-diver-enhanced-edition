#include "hud_text.inc"
#include <optional>

namespace terra_scores {
// Wrap the same semibold type used by the leaderboard. Keep placement
// clauses on separate lines, and split long words at UTF-8 boundaries.
static std::vector<std::string> toast_lines(std::string_view text, float size, float width) {
    std::vector<std::string> lines;
    text = text.substr(0, text.find('\0'));
    while (!text.empty()) {
        const auto clause_end = text.find('\n');
        const auto dot = text.find("·");
        const auto end = std::min(clause_end, dot);
        auto clause = text.substr(0, end);
        while (!clause.empty()) {
            const auto start = clause.find_first_not_of(" \t\r");
            if (start == clause.npos) break;
            clause.remove_prefix(start);
            const char* cursor = clause.data();
            size_t remaining = clause.size(), fit = 0, last_space = 0;
            float used = 0;
            while (remaining) {
                const char* glyph = cursor;
                SDL_StepUTF8(&cursor, &remaining);
                if (*glyph == ' ') last_space = fit;
                used += ui_text_width(size, std::string(glyph, cursor), true);
                if (fit && used > width) break;
                fit = clause.size() - remaining;
            }
            if (fit < clause.size() && last_space) fit = last_space;
            lines.emplace_back(clause.substr(0, fit));
            clause.remove_prefix(fit);
        }
        if (end == text.npos) break;
        text.remove_prefix(end + (end == dot ? std::string_view("·").size() : 1));
    }
    return lines;
}

static void draw_score_toast(score_notice::Icon icon, const std::string& message) {
    if (g_out_w <= 0 || g_out_h <= 0) return;
    const float u = std::min(g_out_w / 540.f, g_out_h / 540.f);
    const auto picture = picture_rect(g_out_w, g_out_h, std::max(1, g_tex_w), std::max(1, g_tex_h), bios_pal(), picture_scale);
    const float side = g_out_w - (picture.x + picture.w);
    // A 3:2 screen still has room for the heading. Keep the insets small
    // there and on 16:10, reserving the overlay for near-4:3 windows.
    const bool beside = side >= 44 * u;
    const float margin = std::round(beside ? std::min(5 * u, .035f * side) : 5 * u);
    const float pad = std::round(beside ? std::min(6 * u, .04f * side) : 6 * u);
    const float width = std::min(240 * u, (beside ? side : float(g_out_w)) - 2 * margin);
    const float content = width - 2 * pad;
    const float cell = std::max(1.f, std::floor(std::min(12 * u, content / 8)));
    const float body_size = std::min(16 * u, content / 3.5f);
    const float line_height = std::ceil(body_size * 1.15f);

    std::string_view details(message);
    const std::string rank(score_notice::take_verified_rank(details));
    const auto lines = toast_lines(details, body_size, content);
    const float rank_size = rank.empty() ? 0 : std::floor(std::min(24 * u, content / rank.size()));
    const float icon_size = std::round(cell * 1.4f);
    const bool with_icon = icon != score_notice::Icon::None && content - icon_size - pad >= 8 * 8;
    const float icon_space = with_icon ? icon_size + pad : 0;
    const float title_size = std::max(1.f, std::floor(std::min(cell, (content - icon_space) / 8)));
    const float header_height = 2 * pad + std::max(title_size, with_icon ? icon_size : 0.f);
    const float body_y = header_height + pad + rank_size + (rank_size && !lines.empty() ? pad : 0);
    const float height = body_y + line_height * lines.size() + pad;
    const float x = std::round(beside ? picture.x + picture.w + (side - width) / 2 : g_out_w - width - margin);
    const float y = margin;
    using namespace pause_theme;
    ui_fill_rounded({x, y, width, height}, 0, panel);
    ui_fill_rounded({x, y, width, header_height}, 0, header);
    ui_fill_rounded({x, y, width, std::max(1.f, std::round(u * 2))}, 0, ember);
    auto hud_label = [&](float left, float top, float size, const std::string& s, SDL_FColor color) {
        if (hud_text::draw(s, left, top, size, color)) return;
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
              rank.empty() ? "HI-SCORE" : "VERIFIED", gold);
    if (!rank.empty()) hud_label(x + pad, y + header_height + pad, rank_size, rank, ink);
    for (size_t i = 0; i < lines.size(); ++i)
        ui_text(x + pad, y + body_y + (i + .5f) * line_height, body_size, lines[i], ink, true, UiAlign::Left);
}
} // namespace terra_scores
