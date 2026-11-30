// SDL may deliver both ends of a quick tap in one event pump. Keep the press
// until the next local combat sample, using the same player and action maps.
static uint16_t pending_presses[kHostSlots]{};

bool terra_low_lag_combat() {
#ifdef TERRA_STV
    return false;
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

static uint16_t apply_combat_presses(int slot, uint16_t held) {
    uint16_t pressed = pending_presses[slot] & ~B_START;
    pending_presses[slot] = 0;
    if (!pressed || !terra_low_lag_combat()) return held;
    // A new held direction takes precedence over a released tap on that axis.
    if (held & (B_LEFT | B_RIGHT)) pressed &= ~(B_LEFT | B_RIGHT);
    if (held & (B_UP | B_DOWN)) pressed &= ~(B_UP | B_DOWN);
    return held | pressed;
}
