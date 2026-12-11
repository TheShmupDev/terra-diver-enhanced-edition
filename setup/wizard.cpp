#include "release_version.h"
#include "wizard.h"
#include "launcher_tiles.h"
#include "../src/desktop/crt_modes.h"
#include "../src/desktop/game_focus.h"
#include "../src/practise_setup.h"
#include "../src/oubu_setting.h"
#include "../src/scoring_fixes.h"
#include "oubu.h"
#ifdef _WIN32
#include "renderer_preference.h"
#endif
#include <fstream>
#include <vector>
#include <algorithm>
#include <array>
#include <cmath>
#include <charconv>
#include <stdexcept>

namespace setup {
#ifdef __APPLE__
void yield_to_game(SDL_Process* game);
#endif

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
    if (!menu_ship) {
        launcher_tiles::Bank bank;
        if ((has_arcade && launcher_tiles::cartridge(files.home / "stv" / "cartridge.bin", bank)) ||
            (has_saturn && launcher_tiles::disc(files.home / "disc" / "track01.bin", bank))) {
            score_font = bank.font;
            menu_ship = bank.ship;
        }
    }
    if (!has_arcade) {
        arcade_verified = false;
        arcade_badge_stamp.reset();
    }
    has_oubu = ps_disc::installed(files.home / "ps1-oubu");
}

namespace {
constexpr const char* last_play_key = "last_play_edition";

std::optional<Game> remembered_play_edition(const Preferences& launcher) {
    const auto edition = launcher.get("interface", last_play_key, "");
    if (edition == "arcade") return Game::Arcade;
    if (edition == "saturn") return Game::Saturn;
    return std::nullopt;
}
}

void Wizard::sync_play_edition() {
    if (play_edition_chosen) return;
    if ((last_play_edition == Game::Arcade && has_arcade) ||
        (last_play_edition == Game::Saturn && has_saturn)) play_edition = last_play_edition;
    else if (has_arcade) play_edition = Game::Arcade;
    else if (has_saturn) play_edition = Game::Saturn;
    else play_edition.reset();
}

int Wizard::practise_ship_count() const {
    return has_oubu && terra_oubu::from_settings(preferences.get("game", terra_oubu::key, ""),
        preferences.get("game", "saturn_oubu", ""), preferences.get("game", "arcade_oubu", ""),
        preferences.get("game", "enhanced_oubu", "")) ? 4 : 3;
}

int Wizard::practise_bomb_limit() const {
    return practise::max_bombs(terra_scoring::from_settings(preferences.get("game", terra_scoring::key, ""),
        preferences.get("game", "enhanced_bonus_step", ""), preferences.get("game", "enhanced_bonus_cap", ""),
        preferences.get("game", "enhanced_bomb_stock", "")).fixed);
}

void Wizard::load_choices() {
    window_mode = terra_window::from_settings(preferences.get("display", "fullscreen", "false") == "true",
                                              preferences.get("display", "exclusive_fullscreen", "false") == "true");
    const bool early = terra_input_delay::from_settings(preferences.get("display", terra_input_delay::key, ""),
                                                preferences.get("display", "early_sprites", ""),
                                                preferences.get("display", "arcade_early_sprites", ""));
    reduce_input_delay = terra_input_delay::combined_on(early,
        preferences.get("display", terra_input_delay::preview_key, "true") == "true");
    input_delay_edited = false;
    rank_location = terra_rank::from_setting(preferences.get("display", "rank_hud_location", ""));
    rank_units = int(terra_rank::units_from_setting(preferences.get("display", terra_rank::units_key, "")));
    picture_scale = terra_picture::from_setting(preferences.get("display", "picture_scale", "tv"));
    output_size = output_resolution::load_mode(files.home);
#ifdef _WIN32
    renderer = renderer_preference::load(files.home);
#endif
    for (int i = 0; i < 3; ++i) {
        if (preferences.get("display", "vsync", "off") == sync_ids[i])
            vsync = i;
        if (preferences.get("display", "reflex", "off") == reflex_ids[i])
            reflex = i;
    }
    crt = terra_crt::from_setting(preferences.get("display", "crt_filter", "off"));
    rank = int(terra_rank::display_from_setting(preferences.get("display", "rank_hud", "")));
    next_extend_edited = false;
    refresh_next_extend_choice();
    fps_position = terra_fps::configured(preferences.get("display", terra_fps::key, ""));
    credits_position = terra_extend::configured(preferences.get("display", terra_hud::credits_key, ""), terra_hud::default_credits);
    player2_prompt_position = terra_hud::p2_position(preferences.get("display", terra_hud::p2_key, ""));
    auto percent = [&](const char* key, int fallback) {
        const auto value = preferences.get("audio", key, "");
        int level;
        const auto parsed = std::from_chars(value.data(), value.data() + value.size(), level);
        return parsed.ec == std::errc{} && parsed.ptr == value.data() + value.size() &&
               level >= 0 && level <= 100 ? level : fallback;
    };
    volume = percent(terra_audio::master.key, terra_audio::master.initial);
    for (int i = 0; i < terra_audio::Count; ++i)
        channel_volume[i] = percent(terra_audio::controls[i].key, terra_audio::controls[i].initial);
}

Wizard::Wizard(SDL_Window *setup_window, Paths paths)
    : window(setup_window), files(std::move(paths)), update(files.home, files.font.parent_path()), preferences(files.home / "settings.ini"),
      pilot_profile(files.home / "pilot.ini"), page(Page::Files) {
    const Preferences launcher(files.home / "launcher.ini");
    launcher_japanese = launcher.get("interface", "language", "en") == "ja";
    last_play_edition = remembered_play_edition(launcher);
    practise_setup.ship = 1;
    // Older profiles saved zero even when the player never touched rank.
    if (practise::decode(launcher.get("practise", "setup", ""), practise_setup) &&
        practise_setup.rank == 0 && launcher.get("practise", "setup_version", "").empty())
        practise_setup.rank = practise::default_rank(practise_setup.stage, practise_setup.boss);
    refresh_games();
    sync_play_edition();
    show_page(has_saturn || has_arcade ? Page::Ready : Page::Files);
    load_choices();
    try {
        auto next = preferences;
        next.initialize_leaderboard_defaults();
        preferences = std::move(next);
    } catch (const std::exception& e) {
        score_settings_error = e.what();
    }
    submit_score = preferences.online_enabled("score_uploads");
    int count = 0;
    auto ids = SDL_GetGamepads(&count);
    for (int i = 0; i < count; ++i)
        open_controller(ids[i]);
    SDL_free(ids);
    pad_mode = !controllers.empty();
}

static fs::path score_font_path(fs::path notice) {
    notice += ".hud";
    return notice;
}

Wizard::~Wizard() {
    cancel_saturn_badge_check();
    if (saturn_badge_check.valid()) saturn_badge_check.wait();
    if (score_upload.valid()) score_upload.wait();
    std::error_code ignored_notice;
    fs::remove(game_notice_file, ignored_notice);
    if (!game_notice_file.empty()) fs::remove(score_font_path(game_notice_file), ignored_notice);
    if (replay_transfer.valid()) {
        auto result = replay_transfer.get();
        std::error_code ignored;
        if (!result.download.empty()) fs::remove_all(result.download.parent_path(), ignored);
    }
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
        if (auto *c = SDL_OpenGamepad(id)) {
            controllers[id] = c;
            if (!active_controller) use_controller(id);
        }
}

void Wizard::use_controller(SDL_JoystickID id) {
    const auto it = controllers.find(id);
    if (it == controllers.end()) return;
    active_controller = id;
    for (int i = 0; i < 2; ++i)
        trigger_ready[i] = SDL_GetGamepadAxis(it->second,
            i ? SDL_GAMEPAD_AXIS_RIGHT_TRIGGER : SDL_GAMEPAD_AXIS_LEFT_TRIGGER) < 8000;
}

void Wizard::show_page(Page next_page) {
    if (next_page != page && next_page == Page::Pilot)
        return_page = page;
    if (page == Page::Files && next_page != Page::Files) cancel_saturn_badge_check();
    page = next_page;
    feedback.clear();
    error_message.clear();
    if (page == Page::Practise) {
        if (practise_setup.ship > practise_ship_count()) practise_setup.ship = 1;
        practise_setup.bombs = std::min(practise_setup.bombs, practise_bomb_limit());
    }
    if (page == Page::Graphics || page == Page::Sound || page == Page::Hud) {
        preferences = Preferences(files.home / "settings.ini");
        load_choices();
    }
    if (page == Page::Replays || page == Page::Leaderboards) refresh_replays();
    if (page == Page::Files) files_badges_checked = 0;
    if (page == Page::Leaderboards && !board_request.valid()) request_board(board_page, true);
    focus_content = true;
    binding_index = -1;
    quick_controls.cancel();
    binding_gamepad = false;
    if (page == Page::Controls) use_controller(active_controller);
}

void Wizard::test_audio() {
    if (!SDL_WasInit(SDL_INIT_AUDIO) && !SDL_InitSubSystem(SDL_INIT_AUDIO)) {
        feedback = "Check your speaker connection.";
        return;
    }
    if (!sound) {
        SDL_AudioSpec spec{SDL_AUDIO_F32, 1, 44100};
        sound = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, nullptr, nullptr);
    }
    if (!sound) {
        feedback = "Check your speakers and try again.";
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
        feedback = "Check your speakers and try again.";
    else
        feedback = volume ? "Playing test sound." : "Turn up the volume to hear the test.";
}

void Wizard::refresh_next_extend_choice() {
    if (next_extend_edited) return;
    next_extend_position = terra_extend::position_from_setting(
        preferences.get("display", terra_extend::position_key, ""),
        preferences.get("display", "next_extend", "false") == "true", terra_rank::Display(rank),
        terra_rank::Location(rank_location));
}

bool Wizard::save_options() {
    if (page == Page::Graphics) {
        preferences.set("display", "vsync", sync_ids[vsync]);
        preferences.set("display", "crt_filter", terra_crt::keys[crt]);
        preferences.set("display", "reflex", reflex_ids[reflex]);
        // Do not overwrite separate choices in older profiles until the player uses the switch.
        if (input_delay_edited) {
            const char* choice = reduce_input_delay ? "true" : "false";
            preferences.set("display", terra_input_delay::key, choice);
            preferences.set("display", terra_input_delay::preview_key, choice);
        }
        preferences.set("display", "picture_scale", terra_picture::values[picture_scale]);
        preferences.set("display", "fullscreen", window_mode == terra_window::Windowed ? "false" : "true");
        if (window_mode != terra_window::Windowed)
            preferences.set("display", "exclusive_fullscreen", window_mode == terra_window::Fullscreen ? "true" : "false");
    } else if (page == Page::Hud) {
        // No writes for simply viewing the HUD tab, including legacy defaults or conflict fallback.
        auto updated = preferences;
        bool edited = false;
        auto set = [&](const char* key, const char* value) {
            updated.set("display", key, value);
            edited = true;
        };
        if (int(terra_rank::display_from_setting(preferences.get("display", "rank_hud", ""))) != rank)
            set("rank_hud", terra_rank::displays[rank]);
        if (terra_rank::from_setting(preferences.get("display", "rank_hud_location", "")) != rank_location)
            set("rank_hud_location", terra_rank::locations[rank_location]);
        if (int(terra_rank::units_from_setting(preferences.get("display", terra_rank::units_key, ""))) != rank_units)
            set(terra_rank::units_key, terra_rank::units_values[rank_units]);
        if (next_extend_edited) {
            set(terra_extend::position_key, terra_extend::position_values[int(next_extend_position)]);
            set("next_extend", next_extend_position == terra_extend::Position::Off ? "false" : "true");
        }
        if (terra_fps::configured(preferences.get("display", terra_fps::key, "")) != fps_position)
            set(terra_fps::key, terra_fps::values[int(fps_position)]);
        if (terra_extend::configured(preferences.get("display", terra_hud::credits_key, ""), terra_hud::default_credits) != credits_position)
            set(terra_hud::credits_key, terra_extend::position_values[int(credits_position)]);
        if (terra_hud::p2_position(preferences.get("display", terra_hud::p2_key, "")) != player2_prompt_position)
            set(terra_hud::p2_key, terra_extend::position_values[int(player2_prompt_position)]);
        if (!edited) return true;
        try {
            updated.save();
            preferences = std::move(updated);
            next_extend_edited = false;
            return true;
        } catch (const std::exception &e) {
            error_message = e.what();
            return false;
        }
    } else if (page == Page::Sound) {
        preferences.set("audio", terra_audio::master.key, std::to_string(volume));
        for (int i = 0; i < terra_audio::Count; ++i)
            preferences.set("audio", terra_audio::controls[i].key, std::to_string(channel_volume[i]));
    } else {
        return true;
    }
    try {
        preferences.save();
        if (page == Page::Graphics) input_delay_edited = false;
        return true;
    } catch (const std::exception &e) {
        error_message = e.what();
        return false;
    }
}

void Wizard::show_launcher() {
    // A hidden launcher can retain its minimized state across a game session.
    if (!SDL_ShowWindow(window)) return;
    if (SDL_GetWindowFlags(window) & SDL_WINDOW_MINIMIZED) {
        SDL_RestoreWindow(window);
        SDL_SyncWindow(window);
    }
    terra_focus::bring_forward(window);
}

bool Wizard::poll_running_game() {
    if (!game_process)
        return false;
    int exit_code = 0;
    if (!SDL_WaitProcess(game_process, false, &exit_code))
        return true;

    SDL_DestroyProcess(game_process);
    game_process = nullptr;
    std::error_code ignored_notice;
    // The game can exit between the launcher publishing a toast and its next frame.
    if (fs::remove(game_notice_file, ignored_notice))
        toast_until = SDL_GetTicks() + 1000 * score_notice::display_seconds(score_toast.icon);
    else if (!ignored_notice) toast_until = 0; // The game already consumed the notice.
    const auto font_path = score_font_path(game_notice_file);
    score_notice::HudFont tiles;
    if (std::ifstream(font_path, std::ios::binary).read(reinterpret_cast<char*>(tiles.data()), tiles.size()) &&
        SDL_crc32(0, tiles.data(), tiles.size()) == score_notice::font_crc)
        score_font = tiles;
    fs::remove(font_path, ignored_notice);
    game_notice_file.clear();
    preferences = Preferences(files.home / "settings.ini");
    load_choices();
    submit_score = preferences.online_enabled("score_uploads");
    refresh_games();
    if (recording_replay && exit_code == 0) selected_replay = active_replay;
    Page destination = active_replay.empty() || (recording_replay && page == Page::Ready)
        ? Page::Ready : Page::Replays;
    if (active_replay.empty() && page == Page::Practise) destination = page;
    if (!active_replay.empty() && page == Page::Leaderboards) destination = page;
    show_page(destination);
    if (!active_replay.empty()) {
        if (recording_replay) {
            std::error_code ignored;
            if (fs::is_regular_file(active_replay, ignored)) {
                if (!exit_code) feedback = "Recording saved. Play it here or export a copy.";
            } else {
                fs::remove(active_replay.parent_path(), ignored);
                if (!exit_code) error_message = "The game closed before the replay was saved.";
            }
        }
        active_replay.clear();
    }
    if (exit_code != 0) {
        const auto log_path = files.home / "last-game.log";
        error_message = tr("Game closed unexpectedly. Log: ", "ゲームが予期せず終了しました。ログ：") + log_path.u8string();
#ifdef _WIN32
        if (renderer_preference::driver(renderer))
            error_message = tr("Game closed unexpectedly. Try Auto in Graphics. Log: ",
                               "ゲームが予期せず終了しました。画面設定で自動をお試しください。ログ：") + log_path.u8string();
#endif
        std::ifstream log(log_path);
        for (std::string line; std::getline(log, line);)
            if (line.rfind("Replay", 0) == 0 || line.rfind("Terra Diver: Practise", 0) == 0) error_message = line;
    }
    show_launcher();
    return false;
}

bool Wizard::record_run() const {
    const auto choice = preferences.get("replays", "record_run", "");
    if (choice == "true" || choice == "false") return choice == "true";
    return pilot_linked() || !preferences.leaderboard_name().empty();
}

void Wizard::launch(Game edition, bool ship, const fs::path& requested_replay, bool record, bool enhanced) {
    if (game_process) return;
    cancel_saturn_badge_check();
    refresh_games();
    const bool arcade = edition == Game::Arcade;
    if (!(arcade ? has_arcade : has_saturn)) {
        show_page(Page::Files);
        error_message = tr("Game files missing. Run setup again.", "ゲームデータがありません。もう一度取り込んでください。");
        return;
    }
    if (ship) {
        try {
            if (!has_oubu) throw std::runtime_error("Install Obu on the Files tab.");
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
        error_message = tr("Game program missing. Reinstall Terra Diver Enhanced Edition.", "ゲーム本体が見つかりません。Terra Diver Enhanced Edition を再インストールしてください。");
        return;
    }
    std::string engine = fs::absolute(game).lexically_normal().u8string(), cwd = files.home.u8string();
    const char *save = enhanced ? "enhanced.eep" : arcade ? (ship ? "stv-oubu.eep" : "stv.eep") : (ship ? "saturn-oubu.bup" : "backup.bin");
    std::vector<const char *> argv{engine.c_str(), arcade ? "--cartridge" : "--cue",
        arcade ? "stv/cartridge.bin" : ship ? "saturn-oubu/game.cue" : "disc/game.cue",
        "--ship-library", "ps1-oubu", "--settings", "settings.ini", "--save", save};
    std::string tables;
    // Play and the header shortcut share this choice. Practise and explicit
    // replay actions never inherit the Play tab's recording preference.
    const bool capture = requested_replay.empty() && page != Page::Practise && record_run();
    const auto queue = capture && sharing_scores() ? preferences.score_queue().u8string() : std::string{};
    const bool local_recording = capture && queue.empty();
    auto replay = requested_replay;
    if (local_recording) {
        try {
            replay = new_replay(files.home, arcade, ship, enhanced);
            record = true;
        } catch (const std::exception& e) {
            error_message = e.what();
            return;
        }
    }
    const auto replay_path = replay.u8string();
    if (!replay.empty())
        argv.insert(argv.end(), {record ? "--record-replay" : "--play-replay", replay_path.c_str()});
    std::string training;
    if (page == Page::Practise && replay.empty()) {
        if (!practise_setup.valid(practise_bomb_limit()) || practise_setup.ship < 1 ||
            practise_setup.ship > practise_ship_count()) {
            error_message = tr("Check your practise ship and bomb stock.", "機体とボムの数を確認してください。");
            return;
        }
        training = practise::encode(practise_setup);
        argv.insert(argv.end(), {"--practise", training.c_str()});
    }
    if (!queue.empty()) {
        std::error_code error;
        fs::create_directories(fs::u8path(queue), error);
        if (error) {
            error_message = "Cannot save pending highscores. Check the saves folder or turn off online highscores.";
            return;
        }
        argv.insert(argv.end(), {"--ranked-replays", queue.c_str()});
    }
    if (enhanced) argv.push_back("--enhanced"); // Legacy replay request.
    if (arcade && (replay.empty() || record)) argv.push_back("--unified-arcade");
    if (ship) argv.push_back("--oubu");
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
    game_notice_file = files.home / ("score-toast-" + std::to_string(SDL_GetPerformanceCounter()) + ".txt");
    auto environment = SDL_CreateEnvironment(true);
    const bool toast_set = environment && SDL_SetEnvironmentVariable(environment, "TERRA_SCORE_TOAST",
            game_notice_file.filename().string().c_str(), true);
    // A linked pilot can still see their best after turning off future uploads.
    const auto pilot = pilot_linked() ? preferences.leaderboard_name() : std::string{};
    const bool pilot_set = environment && SDL_SetEnvironmentVariable(environment, "TERRA_PILOT_NAME", pilot.c_str(), true);
    if (environment) SDL_SetEnvironmentVariable(environment, "TERRA_GAME_VERSION", terra_version, true);
    // Only fullscreen uses the saved render cap. A windowed launch keeps the
    // saved fullscreen choice for later and uses the window's native drawable.
    const auto launch_output = window_mode == terra_window::Windowed ? output_resolution::native_mode : output_size;
    const bool output_selected = output_resolution::use_child_mode_environment(environment, launch_output);
    const bool output_set = output_resolution::configure_child_mode(environment, launch_output);
    const bool attach_environment = toast_set || pilot_set || (output_selected && output_set);
    const bool environment_attached = attach_environment &&
        SDL_SetPointerProperty(props, SDL_PROP_PROCESS_CREATE_ENVIRONMENT_POINTER, environment);
    const bool output_ready = !output_selected || (output_set && environment_attached);
    if (output_ready) game_process = SDL_CreateProcessWithProperties(props);
    if (environment) SDL_DestroyEnvironment(environment);
    SDL_DestroyProperties(props);
    if (log)
        SDL_CloseIO(log);
    if (!game_process) {
        if (local_recording) {
            std::error_code ignored;
            fs::remove(replay.parent_path(), ignored);
        }
        if (!output_ready)
            error_message = "Could not apply the output resolution. Try again or select Native in Graphics.";
        else
            error_message = tr("Cannot start the game. Reinstall Terra Diver Enhanced Edition.", "ゲームを起動できません。Terra Diver Enhanced Edition を再インストールしてください。");
        return;
    }
#ifdef _WIN32
    terra_focus::allow_child(game_process);
#elif defined(__APPLE__)
    yield_to_game(game_process);
#endif
    // Both Play buttons share this successful process handoff. The launcher
    // has no engine-ready signal; don't wait for a clean exit from a long session.
    int immediate_exit = 0;
    if (requested_replay.empty() && !enhanced &&
        (!SDL_WaitProcess(game_process, false, &immediate_exit) || immediate_exit == 0)) {
        try {
            Preferences launcher(files.home / "launcher.ini");
            if (!training.empty()) {
                launcher.set("practise", "setup", training);
                launcher.set("practise", "setup_version", "2");
            }
            if (!training.empty() || remembered_play_edition(launcher) != edition) {
                launcher.set("interface", last_play_key, arcade ? "arcade" : "saturn");
                launcher.save();
            }
            last_play_edition = edition;
        } catch (const std::exception&) {
            // An unwritable launcher preference must not stop a launched game.
        }
    }
    active_replay = replay;
    recording_replay = record;
    SDL_HideWindow(window);
}

} // namespace setup
