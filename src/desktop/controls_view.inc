static void draw() {
    const Layout layout;
    using namespace pause_theme;
    const SDL_FColor outline = gold;
    SDL_SetRenderDrawColorFloat(g_ren, 0, 0, 0, .64f);
    SDL_RenderFillRect(g_ren, nullptr);
    ui_fill_rounded(layout.panel, 2 * layout.u, panel);
    ui_fill_rounded({layout.panel.x, layout.panel.y, layout.panel.w, 3 * layout.u}, 0, ember);
    auto label = [&](SDL_FRect r, const std::string& text, float size, SDL_FColor color, bool bold,
                     bool left = false) {
        float px = size * layout.u;
        float width = ui_text_width(px, text, bold);
        if (width > r.w - 10 * layout.u && width > 0) px *= (r.w - 10 * layout.u) / width;
        ui_text(left ? r.x + 5 * layout.u : r.x + r.w / 2, r.y + r.h / 2, px, text, color, bold,
                left ? UiAlign::Left : UiAlign::Centre);
    };
    auto button = [&](SDL_FRect r, const std::string& value, bool chosen) {
        if (chosen) ui_fill_rounded({r.x - layout.u, r.y - layout.u, r.w + 2 * layout.u, r.h + 2 * layout.u}, 6 * layout.u, outline);
        ui_fill_rounded(r, 5 * layout.u, chosen ? focus : field);
        label(r, value, 17, ink, chosen);
    };
    label(layout.box(19, 15, 200, 36), quick.active() ? "Quick Setup" : "Controls", 25, ink, true, true);
    const bool capturing = quick.active() || mode == Mode::Listen;
    button(layout.back_button(), capturing ? (open_pad(last_pad) ? "Back / Select  Cancel" : "Esc  Cancel") : "Back",
           selected_row == back_row);
    if (quick.active()) {
        label(layout.box(24, 65, 632, 64), quick.prompt(), 34, outline, true);
        const char* hint = !quick.step ? "Press a key or use your controller." :
                           quick.gamepad ? "Use the same controller." : "Press a key.";
        label(layout.box(24, 132, 632, 36), hint, 18, ink, false);
        label(layout.box(24, 174, 632, 36), notice, 17, muted, false);
        return;
    }
    button(layout.quick_button(), "Quick Setup", selected_row == quick_row);
    label(layout.box(19, 44, 200, 30), "Action", 15, muted, true, true);
    label(layout.box(230, 44, 208, 30), "Keyboard (P1)", 16, ink, true);
    const OpenPad* pad = selected();
    std::string device_name = "Connect a controller";
    if (pad) {
        const char* name = SDL_GetGamepadName(pad->pad);
        device_name = "P" + std::to_string(g_slots.slot_of(pad->id) + 1) + "  " + (name ? name : "Controller");
        if (g_pads.size() > 1) device_name += "  >";
    }
    if (g_pads.size() > 1)
        button(layout.device_button(), device_name, selected_row == -1);
    else
        label(layout.device_button(), device_name, 16, pad ? ink : muted, true);
    for (int i = layout.page * layout.per_page; i < std::min(count, (layout.page + 1) * layout.per_page); ++i) {
        label(layout.row(i, 19, 203), action_label(i), 17, selected_row == i ? outline : ink, selected_row == i, true);
        for (bool is_pad : {false, true}) {
            if (is_pad && keyboard_only(i)) {
                label(layout.cell(i, true), "Keyboard only", 16, muted, false);
                continue;
            }
            if (is_pad && !pad) {
                label(layout.cell(i, true), "-", 16, muted, false);
                continue;
            }
            auto value = binding_list(bindings(i, is_pad), is_pad, true);
            if (value.empty()) value = "Unassigned";
            bool chosen = selected_row == i && controller == is_pad;
            if (chosen && mode == Mode::Listen) value = is_pad ? "Press a button..." : "Press a key...";
            button(layout.cell(i, is_pad), value, chosen);
        }
    }
    if (layout.pages > 1) {
        button(layout.page_button(false), "‹", false);
        button(layout.page_button(true), "›", false);
        label(layout.box(66, layout.footer, 84, 34), std::to_string(layout.page + 1) + " / " +
              std::to_string(layout.pages), 17, ink, true);
    }
    button(layout.reset(false), "Reset keyboard", selected_row == count && !controller);
    if (pad) button(layout.reset(true), "Reset controller", selected_row == count && controller);
    std::string hint = notice;
    if (hint.empty() && mode == Mode::Listen) hint = std::string("Assign ") + action_label(selected_row) +
        (controller ? ". Back / Select cancels." : ". Esc cancels.");
    if (hint.empty()) {
        const auto* input = open_pad(last_pad);
        hint = "↑↓ Move     ←→ Device     ";
        hint += input ? face_name(input, SDL_GAMEPAD_BUTTON_SOUTH) : "Enter";
        hint += " Select     ";
        hint += input ? face_name(input, SDL_GAMEPAD_BUTTON_EAST) : "Esc";
        hint += " Back";
        if (layout.pages > 1) hint += input ? "     LB/RB Page" : "     PgUp/PgDn Page";
    }
    label(layout.box(19, layout.footer + 39, 637, 32), hint, 18, muted, false, true);
    if (mode != Mode::Reset) return;
    SDL_SetRenderDrawColorFloat(g_ren, 0, 0, 0, .68f);
    SDL_RenderFillRect(g_ren, &layout.panel);
    ui_fill_rounded(layout.dialog(104, 218, 472, 165), 12 * layout.u, panel);
    label(layout.dialog(116, 237, 448, 36),
          controller ? "Reset this controller?" : "Reset the keyboard?", 22, ink, true);
    label(layout.dialog(116, 277, 448, 29), "Use the original buttons again.", 16, muted, false);
    button(layout.confirm(false), "Cancel", !confirm_change);
    button(layout.confirm(true), "Reset", confirm_change);
}
