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
        if (!(now == held)) tape.changes.push_back({uint32_t(field), now});
        held = now;
    }
    return held;
}
