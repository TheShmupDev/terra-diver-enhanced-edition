#include "hud_text.inc"

static void open_practise() {
    if (!practise_available() || g_quitting) return;
    practise_from_pause = g_menu_open;
    if (!practise_options.ship && player_state::can_capture()) {
        const int port = ld8(roster::cursors()) ? 0 : 1;
        practise_options.ship = roster::pilot(port) ? 4 : ld8(roster::cursors() + port);
    }
    practise_options.ship = std::clamp(practise_options.ship, 1, choice_count(M_SHIP));
    practise_parent_row = g_menu_at;
    menu_open();
    practise_screen = true;
    g_menu_at = 0;
}

static void draw_boss_preparation() {
    if (g_menu_open || !practise::setting_up_boss()) return;
    SDL_SetRenderDrawColor(g_ren, 0, 0, 0, 255);
    SDL_RenderClear(g_ren);

    constexpr std::string_view label = "SETTING UP BOSS FIGHT";
    const int pixel = std::max(1, int(std::round(std::min(g_out_w / 352.f, g_out_h / 224.f))));
    const int width = int(label.size()) * 8;
    const float left = (g_out_w - width * pixel) / 2;
    const float top = (g_out_h - 16 * pixel) / 2;
    hud_text::draw(label, left, top, 8 * pixel, {1, 1, 1, 1});

    SDL_FRect bar{left, top + 14 * pixel, float(width * pixel), float(2 * pixel)};
    SDL_SetRenderDrawColor(g_ren, 32, 48, 72, 255);
    SDL_RenderFillRect(g_ren, &bar);
    bar.w = std::round(width * practise::boss_progress()) * pixel;
    SDL_SetRenderDrawColor(g_ren, 176, 208, 248, 255);
    SDL_RenderFillRect(g_ren, &bar);
}
