static void draw() {
    const Layout layout;
    const SDL_FColor panel{.075f, .086f, .11f, .99f}, field{.15f, .17f, .21f, 1}, ink{.94f, .95f, .98f, 1};
    const SDL_FColor muted{.70f, .73f, .79f, 1}, focus{.27f, .42f, .66f, 1}, outline{.63f, .78f, 1, 1};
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
    label(layout.box(17, 9, 300, 36), "Controls", 25, ink, true, true);
    button(layout.back_button(), mode == Mode::Listen ? "Cancel" : "Back", false);
    label(layout.box(17, 52, 205, 32), "Default action", 15, muted, true, true);
    label(layout.box(224, 52, 216, 32), "P1 keyboard", 16, ink, true);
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
        label(layout.box(17, 91 + 32 * i, 201, 30), actions[i].label, 16, ink, i < 4, true);
        for (bool is_pad : {false, true}) {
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
    button(layout.reset(false), "Reset keyboard", selected_row == count && !controller);
    button(layout.reset(true), "Reset controller", selected_row == count && controller);
    std::string hint = notice;
    if (hint.empty()) {
        if (mode == Mode::Listen)
            hint = "Esc or controller Back cancels.";
        else
            hint = "Use arrows, D-pad or left stick. Enter or the bottom face button changes a binding.";
    }
    label(layout.box(17, 558, 646, 27), hint, 16, muted, false, true);
    if (mode != Mode::Swap && mode != Mode::Reset) return;
    SDL_SetRenderDrawColorFloat(g_ren, 0, 0, 0, .68f);
    SDL_RenderFillRect(g_ren, &layout.panel);
    ui_fill_rounded(layout.box(104, 218, 472, 165), 12 * layout.u, panel);
    const bool swap = mode == Mode::Swap;
    std::string title = swap         ? "Reassign " + name_of(proposed_binding, controller, true) + "?"
                        : controller ? "Reset this controller?"
                                     : "Reset the keyboard?";
    std::string detail;
    if (swap) {
        auto old = bindings(selected_row, controller);
        if (!old.empty())
            detail =
                std::string(actions[conflicting_action].label) + " will use " + name_of(old.front(), controller, true) + ".";
        else
            detail = std::string("Remove this input from ") + actions[conflicting_action].label + ".";
    } else
        detail = "Restore the default button assignments for this device.";
    label(layout.box(116, 237, 448, 36), title, 22, ink, true);
    label(layout.box(116, 277, 448, 29), detail, 16, muted, false);
    button(layout.confirm(false), "Cancel", !confirm_change);
    button(layout.confirm(true), swap ? "Reassign" : "Reset", confirm_change);
}
