// Input maps keep host shortcuts separate from the guest pad bits.
static void open_practise();
static bool slot_filled;
static std::string slot_description, previous_slot_description;
static Clock::time_point show_slot_until;
static int current_slot() { return g_settings.number("game", "save_slot"); }

static void refresh_slot() {
    slot_description = player_state::available() ? player_state::slot_description(current_slot()) : "";
    previous_slot_description = player_state::available() ? player_state::slot_description(current_slot(), true) : "";
    slot_filled = !slot_description.empty();
}

static void step_slot(int delta) {
    if (!delta) return;
    const int old = current_slot();
    const int slot = (old + delta + player_state::slot_count) % player_state::slot_count;
    g_settings.set("game", "save_slot", std::to_string(slot));
    if (!host_settings_save()) {
        g_settings.set("game", "save_slot", std::to_string(old));
        host_notify("Could not change save slot", "Check write access to the settings file.");
        return;
    }
    refresh_slot();
    if (!g_menu_open) show_slot_until = Clock::now() + std::chrono::milliseconds(1500);
}

static void draw_slot_indicator() {
    if (Clock::now() >= show_slot_until) return;
    const float u = display_scale();
    const auto label = "Slot " + std::to_string(current_slot()) + "  •  " + (slot_filled ? slot_description : "Empty");
    const float width = ui_text_width(15 * u, label, true) + 24 * u;
    SDL_FRect box{8 * u, g_out_h - 38 * u, width, 30 * u};
    ui_fill_rounded(box, 6 * u, {.09f, .1f, .13f, .90f});
    ui_text(box.x + width / 2, box.y + box.h / 2, 15 * u, label, {1, 1, 1, 1}, true);
}

static void state_shortcut(const StateBindings& map, int input) {
    if (!player_state::available() || sat_resuming()) return;
    for (int action = 0; action < terra_shortcuts::Count; ++action) {
        if (std::find(map[action].begin(), map[action].end(), input) == map[action].end()) continue;
        if (action == terra_shortcuts::Practise) { open_practise(); return; }
        if (action == terra_shortcuts::Retry) {
            if (practise::phase == practise::Phase::Playing) player_state::request(player_state::Action::Retry);
            return;
        }
        if (!player_state::slots_available()) return;
        switch (action) {
        case terra_shortcuts::Save:
            show_slot_until = {};
            player_state::request(player_state::Action::Save, current_slot());
            break;
        case terra_shortcuts::Load: player_state::request(player_state::Action::Load, current_slot()); break;
        case terra_shortcuts::Previous: step_slot(-1); break;
        case terra_shortcuts::Next: step_slot(1); break;
        }
        return;
    }
}

static void state_trigger(const SDL_GamepadAxisEvent& axis, bool playable) {
    if (axis.axis != SDL_GAMEPAD_AXIS_LEFT_TRIGGER && axis.axis != SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) return;
    for (auto& pad : g_pads) {
        if (pad.id != axis.which) continue;
        const int index = axis.axis == SDL_GAMEPAD_AXIS_RIGHT_TRIGGER;
        bool& held = pad.held_triggers[index];
        if (axis.value <= pad.map.trigger / 2) held = false;
        if (!held && axis.value > pad.map.trigger) {
            held = true;
            if (playable) state_shortcut(pad.map.shortcuts, SDL_GAMEPAD_BUTTON_COUNT + index);
        }
        return;
    }
}
