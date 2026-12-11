static void open_practise() {
    if (!practise_available() || g_quitting) return;
    practise_from_pause = g_menu_open;
    if (practise::phase != practise::Phase::Off) practise_options = practise::options;
    if (!practise_options.ship && player_state::can_capture()) practise_options.ship = practise::current_ship();
    if (practise_options.ship < 1 || practise_options.ship > choice_count(M_SHIP)) practise_options.ship = 1;
    practise_parent_row = g_menu_at;
    menu_open();
    practise_screen = true;
    g_menu_at = 0;
}
