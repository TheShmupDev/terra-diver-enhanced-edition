#include "wizard.h"
#include "oubu.h"
#include "../src/desktop/oubu_choice.h"
#include <fstream>
#include <vector>
#include <algorithm>
#include <array>
#include <cmath>
#include <stdexcept>

namespace setup {
Paths setup_paths() {
    const char *base = SDL_GetBasePath();
    if (!base)
        throw std::runtime_error(
            "The game folder could not be opened. Extract the full download and try again.");
    char *pref = SDL_GetPrefPath("Terra Diver", "Playtest");
    if (!pref)
        throw std::runtime_error("Your computer could not create a folder for game saves.");
    fs::path home = fs::u8path(pref), root = fs::u8path(base);
    SDL_free(pref);
#ifdef __APPLE__
    return {home, root / ".." / "MacOS" / "TerraDiver", root / "Inter-Regular.ttf"};
#elif defined(_WIN32)
    return {home, root / "Game" / "TerraDiver.exe", root / "Inter-Regular.ttf"};
#else
    return {home, root / "Game" / "TerraDiver", root / "Inter-Regular.ttf"};
#endif
}

void Wizard::refresh_games() {
    has_saturn = disc::installed(files.home / "disc");
    has_arcade = arcade::installed(files.home / "stv");
}

void Wizard::edit_files(Game game) {
    importing = game;
    editing_files = true;
    path_input[0] = 0;
    show_path = false;
    show_page(Page::Disc);
}

void Wizard::load_choices() {
    window_mode = terra_window::from_settings(preferences.get("display", "fullscreen", "false") == "true",
                                              preferences.get("display", "exclusive_fullscreen", "false") == "true");
    reduce_saturn_input_lag = preferences.get("display", "early_sprites", "true") == "true";
    reduce_arcade_sprite_lag = preferences.get("display", "arcade_early_sprites", "false") == "true";
    integer_scaling = preferences.get("display", "picture_scale", "tv") == "integer";
    for (int i = 0; i < 3; ++i) {
        if (preferences.get("display", "vsync", "off") == sync_ids[i])
            vsync = i;
        if (preferences.get("display", "reflex", "boost") == reflex_ids[i])
            reflex = i;
    }
    for (int i = 0; i < 3; ++i)
        if (preferences.get("display", "crt_filter", "off") == crt_ids[i])
            crt = i;
    for (int i = 0; i < 4; ++i)
        if (preferences.get("display", "rank_hud", "off") == rank_ids[i])
            rank = i;
    try {
        volume = std::clamp(std::stoi(preferences.get("audio", "volume", "85")), 0, 100);
    } catch (const std::exception &) {
    }
}

Wizard::Wizard(SDL_Window *setup_window, Paths paths)
    : window(setup_window), files(std::move(paths)), preferences(files.home / "settings.ini") {
    use_oubu = terra_oubu::enabled(files.home);
    refresh_games();
    bool completed = (has_saturn && fs::exists(files.home / "setup-complete")) ||
                     (has_arcade && fs::exists(files.home / "stv-setup-complete"));
    show_page(completed ? Page::Ready : Page::Disc);
    load_choices();
    int count = 0;
    auto ids = SDL_GetGamepads(&count);
    for (int i = 0; i < count; ++i)
        open_controller(ids[i]);
    SDL_free(ids);
}

Wizard::~Wizard() {
    progress.cancel = true;
    if (import_job.valid())
        import_job.wait();
    for (auto &entry : controllers)
        SDL_CloseGamepad(entry.second);
    if (sound)
        SDL_DestroyAudioStream(sound);
    if (game_process)
        SDL_DestroyProcess(game_process);
}

void Wizard::open_controller(SDL_JoystickID id) {
    if (!controllers.count(id))
        if (auto *c = SDL_OpenGamepad(id))
            controllers[id] = c;
}

void Wizard::show_page(Page next_page) {
    page = next_page;
    binding_index = -1;
    feedback.clear();
    error_message.clear();
    focus_next = true;
}

void Wizard::test_audio() {
    if (!SDL_WasInit(SDL_INIT_AUDIO) && !SDL_InitSubSystem(SDL_INIT_AUDIO)) {
        feedback = "No speaker is available. Check the selected audio output.";
        return;
    }
    if (!sound) {
        SDL_AudioSpec spec{SDL_AUDIO_F32, 1, 44100};
        sound = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, nullptr, nullptr);
    }
    if (!sound) {
        feedback = "No speaker could be opened. Check your audio output and try again.";
        return;
    }
    std::array<float, 13230> samples{};
    for (size_t i = 0; i < samples.size(); i++) {
        float t = float(i) / 44100;
        samples[i] = .20f * std::sin(2 * 3.14159265f * 440 * t) * std::min(1.f, t * 100) *
                     std::min(1.f, (.30f - t) * 18);
    }
    SDL_ClearAudioStream(sound);
    SDL_SetAudioStreamGain(sound, volume / 100.f);
    if (!SDL_PutAudioStreamData(sound, samples.data(), int(samples.size() * sizeof(float))) ||
        !SDL_ResumeAudioStreamDevice(sound))
        feedback = "The speaker test could not play. Check your audio output.";
    else
        feedback = volume ? "Playing a short tone." : "Volume is at zero. Raise it to hear the tone.";
}

void Wizard::finish_setup() {
    preferences.set("display", "vsync", sync_ids[vsync]);
    preferences.set("display", "crt_filter", crt_ids[crt]);
    preferences.set("display", "rank_hud", rank_ids[rank]);
    preferences.set("display", "reflex", reflex_ids[reflex]);
    preferences.set("display", "early_sprites", reduce_saturn_input_lag ? "true" : "false");
    preferences.set("display", "arcade_early_sprites", reduce_arcade_sprite_lag ? "true" : "false");
    preferences.set("display", "picture_scale", integer_scaling ? "integer" : "tv");
    preferences.set("display", "fullscreen", window_mode == terra_window::Windowed ? "false" : "true");
    if (window_mode != terra_window::Windowed)
        preferences.set("display", "exclusive_fullscreen", window_mode == terra_window::Fullscreen ? "true" : "false");
    preferences.set("audio", "volume", std::to_string(volume));
    try {
        preferences.save();
        if (has_saturn)
            write_settings_file(files.home / "setup-complete", "1\n");
        if (has_arcade)
            write_settings_file(files.home / "stv-setup-complete", "1\n");
        managing_games = false;
        show_page(Page::Ready);
    } catch (const std::exception &e) {
        error_message = e.what();
    }
}

bool Wizard::poll_running_game() {
    if (!game_process)
        return false;
    int exit_code = 0;
    if (!SDL_WaitProcess(game_process, false, &exit_code))
        return true;

    SDL_DestroyProcess(game_process);
    game_process = nullptr;
    preferences = Preferences(files.home / "settings.ini");
    load_choices();
    refresh_games();
    show_page(Page::Ready);
    if (exit_code != 0)
        error_message = "Game closed unexpectedly. Open Saves & logs.";
    SDL_ShowWindow(window);
    return false;
}

void Wizard::launch(Game edition, bool ship) {
    refresh_games();
    const bool arcade = edition == Game::Arcade;
    if (!(arcade ? has_arcade : has_saturn)) {
        edit_files(edition);
        error_message = "Game files missing. Add them again.";
        return;
    }
    if (ship) {
        try {
            oubu::install(files.font.parent_path() / "oubu", files.home / "stv");
            if (!arcade) {
                progress.cancel = false;
                oubu::prepare_saturn(files.home, progress);
            }
        } catch (const std::exception &e) {
            error_message = e.what();
            return;
        }
    }
    auto game = files.engine;
    if (arcade)
        game.replace_filename("TerraDiverSTV" + game.extension().string());
    if (!fs::is_regular_file(game)) {
        error_message = "Game program missing. Reinstall the playtest.";
        return;
    }
    std::string engine = fs::absolute(game).lexically_normal().u8string(), cwd = files.home.u8string();
    const char *save = arcade ? (ship ? "stv-oubu.eep" : "stv.eep") : (ship ? "saturn-oubu.bup" : "backup.bin");
    std::vector<const char *> argv{engine.c_str(), arcade ? "--cartridge" : "--cue",
        arcade ? "stv/cartridge.bin" : ship ? "saturn-oubu/game.cue" : "disc/game.cue",
        "--settings", "settings.ini", "--save", save};
    std::string tables;
    if (ship && arcade) argv.push_back("--oubu");
    if (ship && !arcade) {
        std::ifstream in(files.home / "saturn-oubu/tables.txt");
        if (!std::getline(in,tables) || tables.empty()) {
            error_message = "Reinstall the Oubu ship files.";
            return;
        }
        argv.insert(argv.end(), {"--cheat", tables.c_str()});
    }
    argv.push_back(nullptr);
    auto props = SDL_CreateProperties();
    SDL_SetPointerProperty(props, SDL_PROP_PROCESS_CREATE_ARGS_POINTER, argv.data());
    SDL_SetStringProperty(props, SDL_PROP_PROCESS_CREATE_WORKING_DIRECTORY_STRING, cwd.c_str());
    // The engine loads relative ASCII paths, including under a Unicode Windows user name.
    auto logfile = files.home / "last-game.log";
    SDL_IOStream *log = SDL_IOFromFile(logfile.u8string().c_str(), "wb");
    if (log) {
        SDL_SetNumberProperty(props, SDL_PROP_PROCESS_CREATE_STDERR_NUMBER, SDL_PROCESS_STDIO_REDIRECT);
        SDL_SetPointerProperty(props, SDL_PROP_PROCESS_CREATE_STDERR_POINTER, log);
    }
    game_process = SDL_CreateProcessWithProperties(props);
    SDL_DestroyProperties(props);
    if (log)
        SDL_CloseIO(log);
    if (!game_process) {
        error_message = "Cannot start the game. Reinstall the playtest.";
        return;
    }
    SDL_HideWindow(window);
}

} // namespace setup
