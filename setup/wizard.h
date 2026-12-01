#pragma once

#include "arcade.h"
#include "preferences.h"
#include "replay_online.h"
#include "../src/desktop/window_mode.h"
#include "../src/desktop/picture_scale.h"
#include <SDL3/SDL.h>
#include <deque>
#include <future>
#include <map>
#include <mutex>
#include <vector>

namespace setup {
namespace fs = std::filesystem;

struct Selection {
    std::mutex mutex;
    bool open = false;
    std::string path, error;
};

struct Paths {
    fs::path home, engine, font;
};
Paths setup_paths();

enum class Game { Saturn, Arcade };
enum class Page { Disc, Controls, Picture, Ready, Replays };
enum class FileDialog { GameFiles, ImportReplay, ExportReplay };

struct Wizard {
    SDL_Window *window;
    Paths files;
    Preferences preferences;
    Selection selection;
    disc::Progress progress;
    std::future<std::string> import_job;
    Page page;
    FileDialog file_dialog = FileDialog::GameFiles;
    std::vector<fs::path> replay_library;
    fs::path selected_replay, active_replay;
    bool recording_replay = false;
    std::future<ReplayTransfer> replay_transfer;
    std::string shared_link;
    char pilot_name[21]{};
    void poll_replay_transfer();
    arcade::Files arcade_files;
    std::deque<std::string> dropped_paths;
    Game importing = Game::Saturn;
    bool has_saturn = false, has_arcade = false, editing_files = false;
    bool quit_requested = false, show_path = false;
    char path_input[2048]{};
    std::string error_message, feedback;
    SDL_AudioStream *sound = nullptr;
    SDL_Process *game_process = nullptr;
    std::map<SDL_JoystickID, SDL_Gamepad *> controllers;
    int binding_index = -1;
    bool binding_gamepad = false, focus_content = true;
    bool trigger_ready[2]{};
    int volume = 85;
    int window_mode = terra_window::Windowed;
    bool reduce_saturn_input_lag = true, reduce_arcade_sprite_lag = true, preview_sprites = true;
    int picture_scale = terra_picture::Fit;
    int vsync = 0, reflex = 2, crt = 0, rank = 0;
    const char *crt_ids[3] = {"off", "lottes-fast", "royale"};
    const char *rank_ids[4] = {"off", "number", "graph", "both"};
    const char *sync_ids[3] = {"off", "on", "adaptive"};
    const char *reflex_ids[3] = {"off", "on", "boost"};
    const char *binding_keys[13] = {"start", "a", "b", "c", "up", "down", "left",
                                    "right", "x", "y", "z", "l",  "r"};
    const char *pad_defaults[13] = {
        "start",        "x",       "a", "b",           "dpup",         "dpdown",
        "dpleft",       "dpright", "y", "lefttrigger", "righttrigger", "leftshoulder",
        "rightshoulder"};
    const char *keyboard_defaults[13] = {"Return", "Z", "X", "C", "Up", "Down", "Left",
                                         "Right",  "A", "S", "D", "Q",  "W"};

    std::string pad_section(SDL_JoystickID id) const;
    std::string gamepad_binding(SDL_JoystickID id, int i) const;
    std::string friendly_pad(SDL_Gamepad *pad, const std::string &value) const;
    static int pad_input(const std::string &name);
    struct ControlRow { int binding; const char *name; };
    std::vector<ControlRow> control_rows() const;
    void assign_control(bool pad, SDL_JoystickID id, int input);
    void select_control(int binding, bool pad);
    bool scroll_to_binding = false;
    void refresh_games();
    void edit_files(Game game);
    void load_choices();
    explicit Wizard(SDL_Window *setup_window, Paths paths);
    ~Wizard();
    void open_controller(SDL_JoystickID id);
    void show_page(Page next_page);
    bool dialog_open();
    void browse(bool select_file = false, FileDialog action = FileDialog::GameFiles);
    void start_import(std::string path);
    void poll_import();
    void handle_event(const SDL_Event &e);
    void test_audio();
    void save_options();
    void launch(Game game, bool ship, const fs::path& replay = {}, bool record = false);
    void refresh_replays();
    void import_replay(const fs::path& path);
    void export_replay(const fs::path& path);
    void record_game(Game game);
    void watch_replay();
    void replays_page();
    bool poll_running_game();
    void files_page();
    void controls_page();
    void picture_page();
    void ready_page();
    void draw();
};
} // namespace setup
