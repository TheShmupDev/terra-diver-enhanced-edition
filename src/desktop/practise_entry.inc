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
    if (player_state::practising && !practise::preparing()) {
        const auto rows = menu_layout().rows;
        for (size_t i = 0; i < rows.size(); ++i)
            if (rows[i].id == M_RETRY) g_menu_at = int(i);
    }
}

static void draw_boss_preparation() {
    if (g_menu_open || practise::phase != practise::Phase::SeekingBoss) return;
    ui_fill_rounded({0, 0, float(g_out_w), float(g_out_h)}, 0, {.06f, .07f, .09f, 1});
    ui_text(g_out_w / 2.0f, g_out_h / 2.0f, 22 * display_scale(), "Preparing boss encounter…", {1, 1, 1, 1}, true);
}
