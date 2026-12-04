// Both the Saturn ports and ST-V cabinet consume this same snapshot through
// their usual I/O paths. Take it on the game's first input read of the field.
static const terra_replay::Pads& replay_pads() {
    using namespace terra_replay;
    static uint64_t sampled = ~0ull;
    static size_t next = 0;
    static Pads held;
    const auto field = sat_vblanks();
    if (field == sampled) return held;
    sampled = field;
    if (mode == Mode::Play) {
        while (next < tape.changes.size() && tape.changes[next].field <= field)
            held = tape.changes[next++].pads;
    } else {
        advance_script();
        sample_host();
        const Pads now{uint16_t(g_script_pressed[0] | g_host_pressed[0]),
                       uint16_t(g_script_pressed[1] | g_host_pressed[1]),
                       g_script_names[1] || (host_drives() && host_pad_connected(1))};
        if (!score_queue.empty() && field > max_fields) {
            queue_score(max_fields);
            mode = Mode::Off;
            held = now;
            return held;
        }
        if (!(now == held)) tape.changes.push_back({uint32_t(field), now});
        held = now;
        if (!score_queue.empty()) {
            const bool arcade = tape.arcade;
            const auto slots = ld16(arcade ? 0x060bd9f6 : 0x060c5576);
            const auto players = ld16(arcade ? 0x060bd9c0 : 0x060c5540);
            const bool final_death = (ld8(arcade ? 0x060bd9a1 : 0x060c5525) & 8) &&
                !ld8(arcade ? 0x060bda28 : 0x060c55ac) && !(players >> 8);
            auto ship = uint8_t(slots >> 8);
            if (ship == 2 && (tape.oubu || (tape.four_ships && ld16(arcade ? 0x060c1076 : 0x060c8bfa) == 9))) ship = 4;
            observe_score(uint32_t(field), ld16(arcade ? 0x0608da80 : 0x0608ffb8),
                ld32(arcade ? 0x060bda30 : 0x060c55b4), ship, now.first,
                ld32(arcade ? 0x0608db98 : 0x06090114), final_death || (!arcade && (slots & 255)) || (players & 255),
                arcade ? ld32(0x0608dbb8) : ld8(0x060901a3));
        }
    }
    return held;
}
