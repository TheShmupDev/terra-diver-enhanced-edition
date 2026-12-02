static void draw() {
    const Layout layout;
    const SDL_FColor panel{.075f, .086f, .11f, .99f}, field{.15f, .17f, .21f, 1}, ink{.94f, .95f, .98f, 1};
    const SDL_FColor muted{.70f, .73f, .79f, 1}, focus{.15f, .40f, .34f, 1}, outline{.53f, .92f, .77f, 1};
    SDL_SetRenderDrawColorFloat(g_ren, 0, 0, 0, .64f);
    SDL_RenderFillRect(g_ren, nullptr);
    ui_fill_rounded(layout.panel, 16 * layout.u, panel);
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
        label(r, value, 16, ink, chosen);
    };
    label(layout.box(19, 15, 200, 36), "Controls", 25, ink, true, true);
    button(layout.back_button(), "Back to game", selected_row == back_row);
    label(layout.box(19, 52, 200, 32), "Action", 15, muted, true, true);
    label(layout.box(230, 52, 208, 32), "Keyboard (P1)", 16, ink, true);
    const OpenPad* pad = selected();
    std::string device_name = "Connect a controller";
    if (pad) {
        const char* name = SDL_GetGamepadName(pad->pad);
        device_name = "P" + std::to_string(g_slots.slot_of(pad->id) + 1) + "  " + (name ? name : "Controller");
        if (g_pads.size() > 1) device_name += "  >";
    }
    if (g_pads.size() > 1)
        button(layout.device_button(), device_name, selected_row < 0);
    else
        label(layout.device_button(), device_name, 16, pad ? ink : muted, true);
    for (int i = 0; i < count; ++i) {
        label(layout.row(i, 19, 203), action_label(i), 16, selected_row == i ? outline : ink, selected_row == i, true);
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
            button(layout.cell(i, is_pad), value, chosen);
        }
    }
    button(layout.reset(false), "Reset keyboard", selected_row == count && !controller);
    button(layout.reset(true), "Reset controller", selected_row == count && controller);
    std::string hint = notice;
    if (hint.empty() && selected_row >= 0 && selected_row < count)
        hint = std::string(keyboard_only(selected_row) ? "Press a key for " : "Press a key or button for ") +
               action_label(selected_row) + ".";
    if (hint.empty() && selected_row == back_row) hint = "All set.";
    label(layout.box(19, 611, 637, 28), hint, 16, muted, false, true);
    if (!resetting) return;
    SDL_SetRenderDrawColorFloat(g_ren, 0, 0, 0, .68f);
    SDL_RenderFillRect(g_ren, &layout.panel);
    ui_fill_rounded(layout.box(104, 218, 472, 165), 12 * layout.u, panel);
    label(layout.box(116, 237, 448, 36), controller ? "Reset this controller?" : "Reset the keyboard?", 22, ink, true);
    label(layout.box(116, 277, 448, 29), "Use the original buttons again.", 16, muted, false);
    button(layout.confirm(false), "Cancel", !confirm_reset);
    button(layout.confirm(true), "Reset", confirm_reset);
}
