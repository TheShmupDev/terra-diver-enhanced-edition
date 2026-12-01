// SDL may deliver both ends of a quick tap in one event pump. Keep the press
// until the next local combat sample, using the same player and action maps.
static uint16_t pending_presses[kHostSlots]{};

bool terra_low_lag_combat() {
#ifdef TERRA_STV
    // JUET reads the two cabinet ports separately in the combat dispatcher.
    return terra_early_sprites && g_cfg.sync < 0 && ld16(0x0608DA80u) == 0x0602;
#else
    // State 2 is the Rev A combat dispatcher. Multiplayer synchronization
    // and multitap reports retain their original sampling points.
    constexpr uint32_t dispatcher_state_address = 0x0608FFB9u;
    constexpr uint8_t combat_state = 2;
    return terra_early_sprites && g_cfg.sync < 0 && !g_cfg.multitap &&
           ld8(dispatcher_state_address) == combat_state;
#endif
}

static void remember_combat_press(const SDL_Event& event) {
    if (!terra_low_lag_combat() || sat_resuming()) return;

    if (event.type == SDL_EVENT_KEY_DOWN) {
        if (event.key.repeat) return;
        for (const auto& [key, button_mask] : g_keys) {
            if (key == event.key.scancode) pending_presses[0] |= button_mask;
        }
        return;
    }

    const auto device = event.gbutton.which;
    const int player_slot = g_slots.slot_of(device);
    if (player_slot < 0) return;
    for (const auto& pad : g_pads) {
        if (pad.id != device) continue;
        for (const auto& binding : pad.map.inputs) {
            if (binding.button == event.gbutton.button) pending_presses[player_slot] |= binding.bit;
        }
    }
}

static void remember_combat_axis(const SDL_GamepadAxisEvent& event, bool playing) {
    if (event.axis >= SDL_GAMEPAD_AXIS_COUNT) return;
    for (auto& pad : g_pads) {
        if (pad.id != event.which) continue;
        const int before = pad.last_axis[event.axis];
        pad.last_axis[event.axis] = event.value;
        if (!playing || sat_resuming() || !terra_low_lag_combat()) return;
        const int slot = g_slots.slot_of(pad.id);
        if (slot < 0) return;
        auto& pressed = pending_presses[slot];
        if (event.axis == SDL_GAMEPAD_AXIS_LEFTX || event.axis == SDL_GAMEPAD_AXIS_LEFTY) {
            const bool horizontal = event.axis == SDL_GAMEPAD_AXIS_LEFTX;
            const uint16_t positive = horizontal ? B_RIGHT : B_DOWN;
            const uint16_t negative = horizontal ? B_LEFT : B_UP;
            if (event.value > pad.map.stick && before <= pad.map.stick)
                pressed = (pressed & ~negative) | positive;
            if (event.value < -pad.map.stick && before >= -pad.map.stick)
                pressed = (pressed & ~positive) | negative;
        } else if (before <= pad.map.trigger && event.value > pad.map.trigger) {
            for (const auto& binding : pad.map.inputs)
                if (binding.axis == event.axis) pressed |= binding.bit;
        }
        return;
    }
}

static uint16_t apply_combat_presses(int slot, uint16_t held) {
#ifdef TERRA_STV
    // Only stretch gameplay switches. Cabinet coin, test, service and start
    // keep their original operator-panel behaviour.
    constexpr uint16_t mask = B_A | B_B | B_C | B_Z | B_LEFT | B_RIGHT | B_UP | B_DOWN;
#else
    constexpr uint16_t mask = uint16_t(~B_START);
#endif
    uint16_t pressed = pending_presses[slot] & mask;
    pending_presses[slot] = 0;
    if (!pressed || !terra_low_lag_combat()) return held;
    // A new held direction takes precedence over a released tap on that axis.
    if (held & (B_LEFT | B_RIGHT)) pressed &= ~(B_LEFT | B_RIGHT);
    if (held & (B_UP | B_DOWN)) pressed &= ~(B_UP | B_DOWN);
    return held | pressed;
}
