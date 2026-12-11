#pragma once
#include "../src/desktop/state_shortcuts.h"
#include "../src/desktop/control_assignment.h"

#include "../src/audio_mix.h"
#include "../src/practise.h"
#include "arcade.h"
#include "ps_disc.h"
#include "launcher_update.h"
#include "preferences.h"
#include "output_resolution.h"
#include "replay_online.h"
#include "../src/desktop/window_mode.h"
#include "../src/desktop/picture_scale.h"
#include "../src/desktop/rank_location.h"
#include "../src/desktop/next_extend_location.h"
#include "../src/desktop/fps_counter.h"
#include "../src/desktop/hud_slots.h"
#include "../src/desktop/menu_tiles.h"
#include "../src/desktop/input_delay.h"
#include "imgui.h"
#include <SDL3/SDL.h>
#include <deque>
#include <future>
#include <map>
#include <mutex>
#include <optional>
#include <vector>

namespace setup {
namespace fs = std::filesystem;

struct Selection {
    std::mutex mutex;
    bool open = false;
    std::vector<std::string> paths;
    std::string error;
};

struct Paths {
    fs::path home, engine, font;
};
Paths setup_paths();

enum class Game { Arcade, Saturn, PlayStation };
enum class Page { Files, Controls, Graphics, Sound, Ready, Replays, Leaderboards, Pilot, GameSettings, Hud, Practise };
enum class FileDialog { GameFiles, SaturnFolder, ArcadeBiosZip, ArcadeGameZip, PlayStationDisc, ImportReplay, ExportReplay };

struct Wizard {
    bool launcher_japanese = false;
    const char* tr(const char* english, const char* japanese) const {
        return launcher_japanese ? japanese : english;
    }
    SDL_Window *window;
    ImFont *enhanced_font = nullptr;
    Paths files;
    LauncherUpdate update;
    void update_controls(bool other_work);
    Preferences preferences, pilot_profile;
    Selection selection;
    disc::Progress progress;
    struct ImportResult {
        std::string failure;
        std::optional<arcade::Files> selection;
        bool installed = false;
    };
    std::future<ImportResult> import_job;
    Page page, return_page = Page::Replays;
    bool pad_mode = false, back_owned = false;
    std::future<PilotLink> pilot_link;
    char pilot_name_draft[64]{};
    bool pilot_linked() const;
    Uint64 next_pilot_check = 0;
    bool creating_pilot = false, pilot_create_failed = false, pilot_device_unavailable = false;
    bool pilot_share_draft = false, creating_pilot_share = false;
    std::string rejected_pilot_name;
    void begin_native_pilot(const std::string& name);
    std::future<PilotLink> pilot_rename;
    bool show_pilot_rename = false;
    char new_pilot_name[64]{};
    std::string pilot_rename_feedback, pilot_rename_error;
    void pilot_rename_controls();
    void poll_pilot_rename();
    void pilot_status();
    void pilot_controls();
    void poll_pilot();
    bool choosing_path = false;
    fs::path browse_folder;
    struct FileChoice { fs::path path; bool folder; };
    std::vector<FileChoice> file_choices;
    std::string folder_error;
    void list_folder(const fs::path& folder);
    void controller_files();
    void close_picker();
    FileDialog file_dialog = FileDialog::GameFiles;
    std::vector<fs::path> replay_library;
    fs::path selected_replay, active_replay;
    bool recording_replay = false;
    bool record_run() const;
    static fs::path new_replay(const fs::path& home, bool arcade, bool ship, bool enhanced);
    std::future<ReplayTransfer> replay_transfer;
    std::future<ReplayBoard> board_request;
    std::optional<ReplayBoard> online_board;
    int board_scoring_fixes[3] = {};
    void leaderboards_page();
    unsigned board_page = 1;
    // First displayed page in each batch returned by the scores service.
    std::vector<unsigned> board_batch_starts{1};
    unsigned board_batch(unsigned page_number) const;
    int board_edition = 0, board_settings = 0, board_difficulty = standard_difficulty_choice;
    std::string board_error;
    void request_board(unsigned number, bool refresh = false);
    void score_rows(const std::vector<OnlineRun>& runs, std::size_t first);
    void online_run_controls(const OnlineRun& run);
    std::string shared_link;
    bool submit_score = false;
    std::string score_settings_error, score_upload_status;
    std::future<ReplayTransfer> score_upload;
    std::optional<std::size_t> local_pilot_runs;
    std::future<score_notice::Notice> score_rank;
    Uint64 next_score_check = 0, retry_upload_at = 0;
    std::deque<score_notice::Notice> score_notices;
    score_notice::Notice score_toast;
    Uint64 toast_until = 0;
    fs::path game_notice_file;
    std::optional<score_notice::HudFont> score_font;
    std::optional<menu_tiles::Ship> menu_ship;
    void poll_score_notices();
    void share_scores_control(bool compact = false);
    bool sharing_scores() const;
    void pilot_name_input();
    void score_setup();
    bool save_score_choice(bool enabled, const std::string& name);
    void poll_scores();
    std::string pending_watch_id;
    void poll_replay_transfer();
    arcade::Files arcade_files;
    bool arcade_verified = false, saturn_verified = false, oubu_verified = false;
    bool saturn_badge_checked = false;
    std::optional<media::LibraryStamp> arcade_badge_stamp, saturn_badge_stamp;
    struct SaturnBadgeResult {
        media::LibraryStamp stamp;
        bool verified;
    };
    disc::Progress saturn_badge_progress;
    std::future<SaturnBadgeResult> saturn_badge_check;
    Uint64 files_badges_checked = 0;
    void refresh_file_badges(Uint64 now = SDL_GetTicks());
    void cancel_saturn_badge_check();
    std::deque<std::string> dropped_paths;
    Game importing = Game::Saturn;
    bool has_saturn = false, has_arcade = false, has_oubu = false;
    bool quit_requested = false;
    std::string error_message, feedback;
    SDL_AudioStream *sound = nullptr;
    SDL_Process *game_process = nullptr;
    std::map<SDL_JoystickID, SDL_Gamepad *> controllers;
    SDL_JoystickID active_controller = 0;
    void use_controller(SDL_JoystickID id);
    int binding_index = -1;
    bool binding_gamepad = false, focus_content = true;
    bool trigger_ready[2]{};
    int volume = 85;
    int channel_volume[terra_audio::Count]{};
    int window_mode = terra_window::Windowed;
    bool reduce_input_delay = true, input_delay_edited = false;
    terra_extend::Position next_extend_position = terra_extend::Position::Off;
    terra_fps::Position fps_position = terra_fps::Position::Off;
    terra_hud::Position credits_position = terra_hud::default_credits;
    terra_hud::Position player2_prompt_position = terra_hud::default_p2;
    bool next_extend_edited = false;
    void refresh_next_extend_choice();
    int rank_location = terra_rank::BottomLeft;
    int rank_units = int(terra_rank::default_units);
    int picture_scale = terra_picture::Fit;
    output_resolution::Mode output_size = output_resolution::native_mode;
    output_resolution::DisplayModes output_modes{};
    Uint64 output_modes_refresh = 0;
#ifdef _WIN32
    int renderer = 0;
#endif
    int vsync = 0, reflex = 0, crt = 0, rank = int(terra_rank::default_display);
    const char *sync_ids[3] = {"off", "on", "adaptive"};
    const char *reflex_ids[3] = {"off", "on", "boost"};
    static constexpr int saturn_x = 8, saturn_l = 11, saturn_r = 12, coin_binding = 13;
    static constexpr int guest_bindings = coin_binding + 1;
    static constexpr int binding_count = guest_bindings + terra_shortcuts::Count;
    struct GuestBinding { const char *key, *keyboard, *pad; };
    static constexpr GuestBinding guest[guest_bindings] = {
        {"start", "Return", "start"}, {"a", "Z", "x"}, {"b", "X", "a"}, {"c", "C", "b"},
        {"up", "Up", "dpup"}, {"down", "Down", "dpdown"}, {"left", "Left", "dpleft"},
        {"right", "Right", "dpright"}, {"x", "A", "y"}, {"y", "S", "lefttrigger"},
        {"z", "D", "righttrigger"}, {"l", "Q", "leftshoulder"}, {"r", "W", "rightshoulder"},
        {"arcade_coin", "A", "leftshoulder"}
    };
    static const char *binding_key(int i) {
        return i < guest_bindings ? guest[i].key : terra_shortcuts::definitions[i - guest_bindings].key;
    }
    static const char *keyboard_default(int i) {
        return i < guest_bindings ? guest[i].keyboard : terra_shortcuts::definitions[i - guest_bindings].keyboard;
    }
    static const char *pad_default(int i) { return i < guest_bindings ? guest[i].pad : i - guest_bindings == terra_shortcuts::Practise ? "rightstick" : ""; }

    std::string pad_section(SDL_JoystickID id) const;
    std::string gamepad_binding(SDL_JoystickID id, int i) const;
    std::string friendly_pad(SDL_Gamepad *pad, const std::string &value) const;
    static int pad_input(const std::string &name);
    struct ControlRow { int binding; const char *name; };
    std::vector<ControlRow> control_rows() const;
    void assign_control(bool pad, SDL_JoystickID id, int input);
    void select_control(int binding, bool pad);
    terra_controls::QuickSetup quick_controls;
    bool quick_arcade = true;
    bool capturing_control() const { return binding_index >= 0 || quick_controls.active(); }
    void save_preference(const char *section, const char *key, const char *value);
    void transfer_progress();
    void refresh_games();
    void load_choices();
    explicit Wizard(SDL_Window *setup_window, Paths paths);
    ~Wizard();
    void show_launcher();
    bool button(const char* text, bool primary = false, ImVec2 size = {0, 40}) const;
    void open_controller(SDL_JoystickID id);
    void show_page(Page next_page);
    bool dialog_open();
    void browse(bool select_file = false, FileDialog action = FileDialog::GameFiles);
    void start_import(std::string path, std::optional<Game> edition = {},
                      arcade::ZipKind kind = arcade::ZipKind::Auto);
    void poll_import();
    void handle_event(const SDL_Event &e);
    void test_audio();
    bool save_options();
    void launch(Game game, bool ship, const fs::path& replay = {}, bool record = false, bool enhanced = false);
    void refresh_replays();
    void import_replay(const fs::path& path);
    void export_replay(const fs::path& path);
    void record_game(Game game, bool enhanced = false);
    void watch_replay();
    void replays_page();
    void share_replay_controls();
    bool poll_running_game();
    void files_page();
    void controls_page();
    void graphics_page();
    void sound_page();
    void hud_page();
    std::string navigation_hint(bool busy) const;
    void ready_page();
    practise::Options practise_setup;
    int practise_ship_count() const;
    int practise_bomb_limit() const;
    void practise_page();
    void game_settings_page();
    std::optional<Game> focus_file_edition;
    std::optional<Game> play_edition; // launcher-only choice; never changes game settings
    std::optional<Game> last_play_edition; // last successful normal process handoff
    bool play_edition_chosen = false;
    void sync_play_edition();
    enum class StartupUpdateAction { Wait, Later, Install, ReadNotes };
    StartupUpdateAction draw_startup_update();
    void open_update_notes();
    void draw(SDL_Texture* logo);
};
} // namespace setup
