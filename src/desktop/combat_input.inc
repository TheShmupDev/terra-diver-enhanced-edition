// SDL may deliver both ends of a quick tap in one event pump. Keep the press
// until the next local combat sample, using the same player and action maps.
static uint16_t pending_presses[kHostSlots]{};

bool terra_low_lag_combat() {
#ifdef TERRA_STV
    return false;
#else
    // State 2 is the Rev A combat dispatcher. Multiplayer synchronization
    // and multitap reports retain their original sampling points.
    return terra_early_sprites && g_cfg.sync < 0 && !g_cfg.multitap && ld8(0x0608FFB9u) == 2;
#endif
}

static void remember_combat_press(const SDL_Event& e) {
    if (!terra_low_lag_combat() || sat_resuming()) return;
    if (e.type == SDL_EVENT_KEY_DOWN) {
        if (!e.key.repeat)
            for (const auto& [key, bit] : g_keys)
                if (key == e.key.scancode) pending_presses[0] |= bit;
    } else {
        int slot = g_slots.slot_of(e.gbutton.which);
        if (slot < 0) return;
        for (const auto& pad : g_pads)
            if (pad.id == e.gbutton.which)
                for (const auto& binding : pad.map.inputs)
                    if (binding.button == e.gbutton.button) pending_presses[slot] |= binding.bit;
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
