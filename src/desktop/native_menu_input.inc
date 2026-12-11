// These are the interactive front-end states of the two original games.
static bool native_pointer_menu() {
#ifdef TERRA_STV
    const auto scene = ld16(0x0608da80);
    return scene == 0x0a01 || scene == 0x0702; // Pilot select and rankings
#else
    switch (ld16(0x0608ffb8)) {
    case 0x0203: // Title choices
    case 0x0902: // Rankings
    case 0x0801: // Training
    case 0x0b01: // Pilot select
    case 0x1001: // Options
        return true;
    default: return false;
    }
#endif
}

#ifndef TERRA_STV
// Training, Options and pilot select already repeat in the original game.
// The Saturn title carousel reads only new presses. Give just its physical
// direction a release edge on the guest clock, before the input is recorded.
struct TitleDirection {
    Uint64 since{};
    uint16_t held{};
};
static TitleDirection title_direction[kHostSlots];
static uint16_t title_menu_input(int slot, uint16_t buttons) {
    auto& last = title_direction[slot];
    const uint16_t direction = buttons & (B_UP | B_DOWN | B_LEFT | B_RIGHT);
    if (!direction || (direction & g_held_over[slot]) || ld16(0x0608ffb8) != 0x0203) {
        last = {};
        return buttons;
    }
    const Uint64 field = sat_vblanks();
    if (direction != last.held || field < last.since) last = {field, direction};
    const auto elapsed = field - last.since;
    return elapsed >= 19 && (elapsed - 19) % 8 < 2 ? buttons & ~direction : buttons;
}
#endif
