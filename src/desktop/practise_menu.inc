// Numeric rows share hit targets and navigation with the save-slot stepper.
static bool practise_screen, practise_from_pause;
static int practise_parent_row;
static practise::Options practise_options;
static bool& repeat_after_clear() {
    return practise_screen ? practise_options.repeat : practise::options.repeat;
}
struct PractiseRow {
    MenuId id;
    const char* label;
    int practise::Options::*value;
    int min, max;
};
static constexpr PractiseRow practise_rows[] = {
    {M_STAGE, "Stage", &practise::Options::stage, 1, 6},
    {M_START_RANK, "Starting difficulty (rank)", &practise::Options::rank, 0, 255},
    {M_POWER, "Shot power", &practise::Options::power, 0, 5},
    {M_BOMBS, "Bombs", &practise::Options::bombs, 0, 7},
    {M_LIVES, "Starting lives", &practise::Options::lives, 1, 10}
};
static const PractiseRow* practise_row(MenuId id) {
    for (const auto& row : practise_rows) if (row.id == id) return &row;
    return nullptr;
}
static const terra_audio::VolumeControl* volume_control(MenuId id) {
    if (id == M_MASTER_VOLUME) return &terra_audio::master;
    if (id < M_MUSIC_VOLUME || id > M_MENU_VOLUME) return nullptr;
    return &terra_audio::controls[id - M_MUSIC_VOLUME];
}
static void step_number(MenuId id, int delta) {
    if (const auto* control = volume_control(id)) {
        const int previous = g_settings.number("audio", control->key);
        const int level = std::clamp(previous + delta, 0, 100);
        if (level == previous) return;
        g_settings.set("audio", control->key, std::to_string(level));
        if (host_settings_save()) {
            load_audio_mix(g_settings);
            if (id == M_MASTER_VOLUME && g_audio) SDL_SetAudioStreamGain(g_audio, level / 100.f);
        } else {
            g_settings.set("audio", control->key, std::to_string(previous));
            host_notify("Could not save volume", "Check write access to the settings file.");
        }
    } else if (id == M_SLOT) step_slot(delta);
    else if (const auto* row = practise_row(id)) {
        int& value = practise_options.*row->value;
        const int max = id == M_BOMBS ? practise::max_bombs() : row->max;
        const int size = max - row->min + 1;
        const int next = row->min + (value - row->min + delta % size + size) % size;
        if (id == M_STAGE) practise_options.select_start(next, practise_options.boss);
        else value = next;
    }
}
static bool large_range(MenuId id) { return volume_control(id) || id == M_SLOT || id == M_START_RANK || (id == M_BOMBS && enhanced::extend_stock); }
static bool practise_available() {
    return player_state::available() && !sat_resuming() && !practise::preparing();
}
