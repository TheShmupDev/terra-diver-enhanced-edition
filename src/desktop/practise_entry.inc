static void open_practise() {
    if (!practise_available() || g_quitting) return;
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

static bool show_practise_entry() {
    return !g_menu_open && !sat_resuming() && player_state::available() &&
           (player_state::practising || practise::front_end() || practise::phase == practise::Phase::Waiting ||
            (g_touchscreen && player_state::can_capture()));
}

static std::string practise_entry_label() {
    std::string label = practise::preparing() ? "Practise setup" : player_state::practising ? "Practising" :
                        practise::phase == practise::Phase::Waiting ? "Practise: choose your ship" : "Practise";
    if (g_touchscreen && g_pads.empty()) return label;
    const auto& keys = keyboard_shortcuts[terra_shortcuts::Practise];
    if (!keys.empty()) label += "  " + controls::name_of(keys.front(), false, true);
    if (!g_pads.empty()) {
        const auto& buttons = g_pads.front().map.shortcuts[terra_shortcuts::Practise];
        if (!buttons.empty()) label += "  /  " + controls::name_of(buttons.front(), true, true);
    }
    return label;
}

static SDL_FRect practise_entry_box(const std::string& label) {
    const float u = display_scale();
    return {8 * u, 8 * u, ui_text_width(14 * u, label, true) + 24 * u, 30 * u};
}
static bool tap_practise_entry(float x, float y) {
    if (!show_practise_entry() || !inside(practise_entry_box(practise_entry_label()), x, y)) return false;
    open_practise();
    return true;
}
static void draw_practise_entry() {
    if (!show_practise_entry()) return;
    if (practise::phase == practise::Phase::SeekingBoss) {
        ui_fill_rounded({0, 0, float(g_out_w), float(g_out_h)}, 0, {.06f, .07f, .09f, 1});
        ui_text(g_out_w / 2.0f, g_out_h / 2.0f, 22 * display_scale(), "Preparing boss encounter…", {1, 1, 1, 1}, true);
    }
    const auto label = practise_entry_label();
    const auto box = practise_entry_box(label);
    ui_fill_rounded(box, 6 * display_scale(), {.09f, .1f, .13f, .90f});
    ui_text(box.x + box.w / 2, box.y + box.h / 2, 14 * display_scale(), label, {.95f, .98f, .97f, 1}, true);
}
