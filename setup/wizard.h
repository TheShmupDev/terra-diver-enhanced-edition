#pragma once

#include "arcade.h"
#include "preferences.h"
#include "../src/desktop/window_mode.h"
#include <SDL3/SDL.h>
#include <deque>
#include <future>
#include <map>
#include <mutex>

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
enum class Page { Disc, Controls, Picture, Ready };

struct Wizard {
    SDL_Window *window;
    Paths files;
    Preferences preferences;
    Selection selection;
    disc::Progress progress;
    std::future<std::string> import_job;
    Page page;
    arcade::Files arcade_files;
    std::deque<std::string> dropped_paths;
    Game importing = Game::Saturn;
    bool managing_games = false, use_oubu = false;
    bool has_saturn = false, has_arcade = false, editing_files = false;
    bool quit_requested = false, show_path = false;
    char path_input[2048]{};
    std::string error_message, feedback;
    SDL_AudioStream *sound = nullptr;
    SDL_Process *game_process = nullptr;
    std::map<SDL_JoystickID, SDL_Gamepad *> controllers;
    int binding_index = -1;
    bool binding_gamepad = false, focus_next = true;
    bool trigger_ready[2]{};
    int volume = 85;
    int window_mode = terra_window::Windowed;
    bool reduce_saturn_input_lag = true, reduce_arcade_sprite_lag = false,
         integer_scaling = false;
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
    bool conflicts(bool pad, SDL_JoystickID id, int candidate) const;
    void refresh_games();
    void edit_files(Game game);
    void load_choices();
    explicit Wizard(SDL_Window *setup_window, Paths paths);
    ~Wizard();
    void open_controller(SDL_JoystickID id);
    void show_page(Page next_page);
    bool dialog_open();
    void browse(bool select_file = false);
    void start_import(std::string path);
    void poll_import();
    void handle_event(const SDL_Event &e);
    void test_audio();
    void finish_setup();
    void launch(Game game, bool ship);
    bool poll_running_game();
    void files_page();
    void controls_page();
    void picture_page();
    void ready_page();
    void draw();
};
} // namespace setup
