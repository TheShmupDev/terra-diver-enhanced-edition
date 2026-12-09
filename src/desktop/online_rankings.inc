// Presentation only. The local ranking and initials remain owned by the Sega game.
#include <memory>
#include <future>
#include "../../setup/replay_board.h"
#include "../../setup/system_curl.h"
#include "../../setup/replay_transport.h"
#include "../session_action.h"
#include <sstream>

#include "score_notice.h"
#include "ship_icons.h"
static void notify_highscore(const score_notice::Notice& message, bool immediate = false);

namespace terra_scores {
constexpr const char* edition_keys[] = {"arcade", "saturn"};
constexpr const char* edition_labels[] = {"Arcade", "Saturn"};
constexpr const char* ship_keys[] = {"all", "toryu", "shiden", "hoga", "oubu"};
constexpr const char* ship_labels[] = {"All ships", "Toryu", "Shiden", "Hoga", "Obu"};

constexpr const char* timing_keys[] = {"all", "slowdown", "no-slowdown"};
constexpr const char* timing_labels[] = {"All", "On", "Off"};

constexpr const char* fixes_keys[] = {"off", "on"};
constexpr const char* fixes_labels[] = {"Off", "On"};

struct Score { std::string pilot, value, place, replay; int ship, level, stage, scoring_mask; bool slowdown, pending; };
struct Board {
    std::vector<Score> rows;
    Uint64 retry_at = 0;
    bool verified = false, offline = false;
};
static Board boards[std::size(edition_keys)][std::size(ship_keys)][std::size(timing_keys)][9][std::size(fixes_keys)];
#ifdef TERRA_STV
constexpr int local_edition = 0;
#else
constexpr int local_edition = 1;
#endif
static int edition = local_edition, ship = 0, timing = 0, difficulty = 0, fixes = 0;
static bool fixes_help = false;
static SDL_Process* process = nullptr;
static Board* fetching = nullptr;
static size_t cursor = 0;
static std::optional<Score> selected;
static std::future<std::string> replay_request;
static bool replay_loading = false;
static std::string replay_error;
static const char* replay_status = nullptr;
static Board& current_board() { return boards[edition][ship][timing][difficulty][fixes]; }
static bool valid_id(std::string_view text) {
    return text.size() == 32 && text.find_first_not_of("0123456789abcdef") == text.npos;
}
static const char* unavailable(const Score& score) {
    if (score.pending) return "This score is still being verified.";
    if (edition != local_edition) return "Open this edition to watch its replays.";
    if (!terra_session::prepare_watch) return "Replay playback is unavailable in this session.";
    if (score.replay.empty()) return "No replay is available for this score.";
    return nullptr;
}
static void open_row(size_t at) {
    const auto& rows = current_board().rows;
    if (at >= rows.size()) return;
    cursor = at;
    replay_status = unavailable(rows[at]);
    if (replay_status) return; // No confirmation for unavailable replays.
    selected = rows[at]; // Freeze this exact ID even if the board refreshes during the modal.
    replay_error.clear();
}
static void close_row() {
    selected.reset();
    replay_loading = false; // Cancel affects the action, even if bounded curl is still exiting.
    replay_error.clear();
}
static void confirm_replay() {
    if (!selected || replay_request.valid() || unavailable(*selected)) return;
    auto id = selected->replay;
    replay_error.clear();
    try {
        replay_request = std::async(std::launch::async, [id=std::move(id)] {
            if (!valid_id(id)) throw std::runtime_error("Invalid replay ID.");
            auto reply = setup::transfer_http({std::string(setup::replay_server) + "/r/" + id + ".tdr"},
                                              terra_replay::max_bytes, 20);
            if (reply.code == "404" || reply.code == "401" || reply.code == "403")
                throw std::runtime_error("This replay is unavailable.");
            if (reply.code != "200") throw std::runtime_error("Could not download the replay. Try again.");
            return std::move(reply.body);
        });
        replay_loading = true;
    } catch (const std::exception&) {
        replay_error = "Could not start the replay download.";
    }
}
static void poll_replay() {
    if (!replay_request.valid() || replay_request.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return;
    try {
        auto bytes = replay_request.get();
        if (!replay_loading || !selected || !pause_board_open) return;
        replay_loading = false;
        replay_error = terra_session::prepare_watch(bytes, local_edition == 0, selected->level,
                                                    selected->slowdown, selected->scoring_mask);
        if (replay_error.empty()) {
            terra_replay::abandon_score_on_exit = true;
            terra_session::action = terra_session::Action::WatchReplay;
            menu_quit(false);
        }
    } catch (const std::exception& error) {
        if (replay_loading) replay_error = error.what();
        replay_loading = false;
    }
}

static bool showing_rankings() {
#ifdef TERRA_STV
    return ld16(0x0608da80) == 0x0702;
#else
    return ld16(0x0608ffb8) == 0x0902;
#endif
}

static bool read_board(const std::string& body, Board& board) {
    std::istringstream lines(body);
    std::string line;
    if (!std::getline(lines, line) || (line != "TDC2" && line != "TDC3" && line != "TDC4" && line != "TDC5" && line != "TDC6")) return false;
    const bool with_id = line == "TDC6";
    const bool with_mode = with_id || line == "TDC5";
    const bool with_stage = with_mode || line == "TDC4";
    const bool with_status = with_stage || line == "TDC3";
    std::vector<Score> rows;
    while (std::getline(lines, line)) {
        std::istringstream fields(line);
        std::string value, craft, slowdown, place, level, pilot, id, pending = "0", stage = "0", scoring_mask = "-1";
        if (!std::getline(fields, value, '\t') || !std::getline(fields, craft, '\t') ||
            !std::getline(fields, slowdown, '\t') || !std::getline(fields, place, '\t') || !std::getline(fields, level, '\t') ||
            (with_status && !std::getline(fields, pending, '\t')) ||
            (with_stage && !std::getline(fields, stage, '\t')) ||
            (with_mode && (!std::getline(fields, scoring_mask, '\t') || (scoring_mask.size() != 1 || scoring_mask[0] < '0' || scoring_mask[0] > '7'))) ||
            (with_id && (!std::getline(fields, id, '\t') || (pending == "1" ? id != "-" : id != "-" && !valid_id(id)))) ||
            !std::getline(fields, pilot) ||
            (pending != "0" && pending != "1") || stage.size() != 1 || stage[0] < '0' || stage[0] > '6' ||
            level.size() != 1 || level[0] < '0' || level[0] > '8' ||
            value.empty() || value.size() > 10 || value.find_first_not_of("0123456789") != value.npos ||
            place.empty() || place.size() > 10 || place[0] == '0' || place.find_first_not_of("0123456789") != place.npos ||
            (slowdown != "0" && slowdown != "1") || craft.size() != 1 || craft[0] < '0' || craft[0] > '4' ||
            pilot.empty() || pilot.size() > 20 || pilot.find_first_not_of(
                "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789 ._-") != pilot.npos || rows.size() == 10)
            return false;
        for (int i = int(value.size()) - 3; i > 0; i -= 3) value.insert(size_t(i), ",");
        rows.push_back({pilot, value, place, id == "-" ? "" : id, craft[0] - '0', level[0] - '0', stage[0] - '0', with_mode ? scoring_mask[0] - '0' : -1, slowdown == "1", pending == "1"});
    }
    board.rows = std::move(rows);
    board.verified = true;
    return true;
}

static void poll_request() {
    int status;
    if (!process || !SDL_WaitProcess(process, false, &status)) return;
    size_t size = 0;
    std::unique_ptr<void, decltype(&SDL_free)> bytes(SDL_ReadProcess(process, &size, &status), SDL_free);
    fetching->offline = setup::curl_exit_code(process, status) != 0 || !bytes || size > 2048 ||
                        !read_board(std::string(static_cast<const char*>(bytes.get()), size), *fetching);
    fetching->retry_at = SDL_GetTicks() + (fetching->offline ? 15000 : 60000);
    SDL_DestroyProcess(process);
    process = nullptr;
    fetching = nullptr;
}

static void request(Board& board) {
    if (process || SDL_GetTicks() < board.retry_at) return;
#ifdef _WIN32
    const char* root = SDL_getenv("SystemRoot");
    const std::string curl = root ? std::string(root) + "/System32/curl.exe" : "";
#else
    const std::string curl = "/usr/bin/curl";
#endif
    auto url = std::string("https://shmupdev.com/api/leaderboard?format=single-credit&levels=1&pending=1&stages=1&edition=") +
                     edition_keys[edition] + "&ship=" + ship_keys[ship] + "&settings=" + timing_keys[timing] +
                     "&difficulty=" + (difficulty ? std::to_string(difficulty) : "all");
    url += std::string("&scoring_modes=1&replay_ids=1&scoring_fixes=") + fixes_keys[fixes];
    const char* args[] = {curl.c_str(), "--disable", "--silent", "--fail", "--proto", "=https",
                          "--connect-timeout", "3", "--max-time", "6", "--max-filesize", "2048", url.c_str(), nullptr};
    process = setup::start_curl(args, true);
    if (process) fetching = &board;
    else { board.offline = true; board.retry_at = SDL_GetTicks() + 15000; }
}

static bool scores_held() {
    return SDL_GetKeyboardState(nullptr)[SDL_SCANCODE_TAB] ||
           std::any_of(g_pads.begin(), g_pads.end(), [](const OpenPad& pad) {
               return SDL_GetGamepadButton(pad.pad, SDL_GAMEPAD_BUTTON_RIGHT_STICK);
           });
}

static bool handle(const SDL_Event& event) {
    if (!pause_board_open && (g_menu_open || sat_resuming() || !showing_rankings())) return false;
    int action = 0;
    const bool back = (event.type == SDL_EVENT_KEY_DOWN && event.key.scancode == SDL_SCANCODE_ESCAPE) ||
        (event.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN &&
         (event.gbutton.button == SDL_GAMEPAD_BUTTON_EAST || event.gbutton.button == SDL_GAMEPAD_BUTTON_BACK));
    const bool accept = (event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat &&
        (event.key.scancode == SDL_SCANCODE_RETURN || event.key.scancode == SDL_SCANCODE_KP_ENTER)) ||
        (event.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN && event.gbutton.button == SDL_GAMEPAD_BUTTON_SOUTH);
    if (pause_board_open && selected && back) { close_row(); return true; }
    if (pause_board_open && accept) {
        if (selected) confirm_replay();
        else if (!fixes_help) open_row(cursor);
        return true;
    }
    if (pause_board_open && !selected && !fixes_help) {
        int delta = 0;
        if (event.type == SDL_EVENT_KEY_DOWN)
            delta = int(event.key.scancode == SDL_SCANCODE_DOWN) - int(event.key.scancode == SDL_SCANCODE_UP);
        else if (event.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN)
            delta = int(event.gbutton.button == SDL_GAMEPAD_BUTTON_DPAD_DOWN) - int(event.gbutton.button == SDL_GAMEPAD_BUTTON_DPAD_UP);
        else if (event.type == SDL_EVENT_MOUSE_WHEEL)
            delta = event.wheel.y > 0 ? -1 : event.wheel.y < 0 ? 1 : 0;
        const auto size = current_board().rows.size();
        if (delta && size) {
            cursor = size_t(std::clamp(int(cursor) + delta, 0, int(size) - 1));
            replay_status = nullptr;
            return true;
        }
    }
    if (pause_board_open && (event.type == SDL_EVENT_FINGER_DOWN ||
        (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN && event.button.which != SDL_TOUCH_MOUSEID))) {
        float x = 0, y = 0;
        if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN)
            SDL_RenderCoordinatesFromWindow(g_ren, event.button.x, event.button.y, &x, &y);
        else { x = event.tfinger.x * g_out_w; y = event.tfinger.y * g_out_h; }
        const float u = std::min(g_out_w / 480.f, g_out_h / 320.f);
        if (u <= 0) return true;
        x = (x - g_out_w/2.f)/u + 224;
        y = (y - g_out_h/2.f)/u + 148;
        if (selected) {
            if (y >= 178 && y <= 207) {
                if (x >= 79 && x <= 204) close_row();
                else if (x >= 244 && x <= 369) confirm_replay();
            }
            return true;
        }
        if (!fixes_help && x >= 10 && x <= 438 && y >= 112 && y < 272) {
            open_row(size_t((y - 112) / 16));
            return true;
        }
        if (x >= 0 && x <= 448) {
            if (y >= 0 && y < 31 && x > 335) action = 1;
            if (y >= 31 && y < 52) action = x < 224 ? 2 : 3;
            if (y >= 52 && y < 73) action = x < 224 ? 5 : 6;
            if (y >= 73 && y < 93) action = x < 224 ? 7 : 8;
        }
    } else if (event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat) {
        if (pause_board_open && event.key.scancode == SDL_SCANCODE_ESCAPE) action = 1;
        if (event.key.scancode == SDL_SCANCODE_F5) action = 6;
        if (event.key.scancode == SDL_SCANCODE_F6) action = 7;
        if (event.key.scancode == SDL_SCANCODE_F1) action = 8;
        if (event.key.scancode == SDL_SCANCODE_TAB) action = 1;
        if (event.key.scancode == SDL_SCANCODE_F3) action = 2;
        if (event.key.scancode == SDL_SCANCODE_F4) action = 3;
        if (event.key.scancode == SDL_SCANCODE_LEFT) action = 4;
        if (event.key.scancode == SDL_SCANCODE_RIGHT) action = 5;
    } else if (event.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) {
        if (pause_board_open && (event.gbutton.button == SDL_GAMEPAD_BUTTON_EAST ||
            event.gbutton.button == SDL_GAMEPAD_BUTTON_BACK)) action = 1;
        if (event.gbutton.button == SDL_GAMEPAD_BUTTON_NORTH) action = 6;
        if (event.gbutton.button == SDL_GAMEPAD_BUTTON_WEST) action = 7;
        if (event.gbutton.button == SDL_GAMEPAD_BUTTON_LEFT_STICK) action = 8;
        if (event.gbutton.button == SDL_GAMEPAD_BUTTON_RIGHT_STICK) action = 1;
        if (event.gbutton.button == SDL_GAMEPAD_BUTTON_LEFT_SHOULDER) action = 2;
        if (event.gbutton.button == SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER) action = 3;
        if (event.gbutton.button == SDL_GAMEPAD_BUTTON_DPAD_LEFT) action = 4;
        if (event.gbutton.button == SDL_GAMEPAD_BUTTON_DPAD_RIGHT) action = 5;
    }
    if ((!action || selected) && pause_board_open) {
        return event.type == SDL_EVENT_KEY_DOWN || event.type == SDL_EVENT_KEY_UP ||
               (event.type >= SDL_EVENT_GAMEPAD_AXIS_MOTION && event.type <= SDL_EVENT_GAMEPAD_BUTTON_UP) ||
               (event.type >= SDL_EVENT_MOUSE_MOTION && event.type <= SDL_EVENT_MOUSE_WHEEL) ||
               (event.type >= SDL_EVENT_FINGER_DOWN && event.type <= SDL_EVENT_FINGER_CANCELED);
    }
    if (!action) return false;
    if (action == 1) {
        replay_status = nullptr;
        // The shortcut is momentary on the score screen. In the pause menu it dismisses the board.
        if (fixes_help) fixes_help = false;
        else pause_board_open = false;
        return true;
    }
    if (!pause_board_open && !scores_held()) return false;
    cursor = 0;
    replay_status = nullptr;
    if (action == 2) edition = (edition + 1) % std::size(edition_keys);
    if (action == 3) ship = (ship + 1) % std::size(ship_keys);
    if (action == 6) difficulty = (difficulty + 1) % 9;
    if (action == 7) fixes = (fixes + 1) % std::size(fixes_keys);
    fixes_help = action == 8 && !fixes_help;
    if (action == 4) timing = (timing + std::size(timing_keys) - 1) % std::size(timing_keys);
    if (action == 5) timing = (timing + 1) % std::size(timing_keys);
    return true;
}

// Older launchers also send upload and verification updates. Only display a credit result.
static void poll_score_toast() {
    static const char* file = SDL_getenv("TERRA_SCORE_TOAST");
    static Uint64 next_check = 0;
    if (!file || SDL_GetTicks() < next_check) return;
    next_check = SDL_GetTicks() + 250;
    const std::string_view name(file);
    constexpr std::string_view prefix = "score-toast-", suffix = ".txt";
    if (name.size() <= prefix.size() + suffix.size() || name.size() > prefix.size() + 20 + suffix.size() ||
        name.substr(0, prefix.size()) != prefix || name.substr(name.size() - suffix.size()) != suffix) return;
    const auto serial = name.substr(prefix.size(), name.size() - prefix.size() - suffix.size());
    if (serial.find_first_not_of("0123456789") != serial.npos) return;
    std::ifstream input(file, std::ios::binary);
    char message[257]{};
    if (!input) return;
    input.read(message, sizeof(message));
    const auto length = input.gcount();
    input.close();
    if (length > 0 && length < sizeof(message)) {
        const auto notice = score_notice::decode({message, static_cast<size_t>(length)});
        if (!score_notice::present(notice.icon, notice.text).rank.empty()) notify_highscore(notice);
    }
    std::remove(file);
}

// Fetch the verified live board only when a credit finishes. Do not consult a
// stale viewer cache, and never wait on the network from the rendering thread.
static void poll_rank_estimate() {
    using namespace terra_replay;
    static std::future<score_notice::Notice> request;
    if (request.valid() && request.wait_for(std::chrono::seconds(0)) == std::future_status::ready)
        notify_highscore(request.get(), true);
    if (request.valid() || !new_local_score) return;
    request = std::async(std::launch::async, setup::live_rank_notice, new_local_score, new_local_ship,
                         g_settings.get("online", "board_name"), new_local_enhanced, new_local_arcade,
                         new_local_difficulty, new_local_rules);
    new_local_score = 0;
}

static void draw() {
    poll_replay();
    poll_rank_estimate();
    poll_score_toast();
    poll_request();
    if (!pause_board_open && (g_menu_open || sat_resuming() || !showing_rankings())) return;
    const float u = std::min(g_out_w / 480.f, g_out_h / 320.f);
    if (u <= 0) return;
    using namespace pause_theme;
    const auto accent = gold;
    const float mid = g_out_w * .5f;
    if (!pause_board_open && !scores_held()) {
        const float bottom = g_out_h - 13*u;
        ui_fill_rounded({mid-128*u,bottom-9*u,256*u,18*u},4*u,panel);
        ui_text(mid,bottom,10*u,"Hold Tab / R3 for internet scores",ink,true);
        return;
    }
    auto& board = current_board();
    request(board);
    const float w = 448*u, h = 296*u, x = mid - w/2, y = (g_out_h-h)/2;
    ui_fill_rounded({x,y,w,h},2*u,panel);
    ui_fill_rounded({x,y,w,2*u},0,ember);
    auto label = [&](float dx,float dy,float size,const std::string& value, SDL_FColor color,bool bold=false,
                     UiAlign align=UiAlign::Left) { ui_text(x+dx*u,y+dy*u,size*u,value,color,bold,align); };
    label(16,19,19,"Internet leaderboard",ink,true);
    label(432,19,10,pause_board_open ? "Esc / B: Back" : "Release Tab / R3: Local",muted,false,UiAlign::Right);
    label(16,43,11,std::string("F3 / LB: ") + edition_labels[edition],accent,true);
    label(228,43,11,std::string("F4 / RB: ") + ship_labels[ship],accent,true);
    label(16,63,11,std::string("< > Slowdown: ") + timing_labels[timing],accent,true);
    label(228,63,11,std::string("F5 / Y: Difficulty ") + (difficulty ? std::to_string(difficulty) : "All"),accent,true);
    label(16,83,11,std::string("F6 / X: Scoring fixes ") + fixes_labels[fixes],accent,true);
    label(228,83,11,"F1 / L3: About scoring fixes",accent,true);
    if (fixes_help) {
        label(16,125,15,"What are scoring fixes?",ink,true);
        label(16,151,12,"Restores the skipped bomb bonus steps,",ink);
        label(16,169,12,"caps each bonus at 32,000, and lets you carry",ink);
        label(16,187,12,"more than seven bombs.",ink);
        if (edition == 0) label(16,214,11,"Some older Arcade runs used only a subset.",muted);
        label(16,280,10,"F1 / L3: Back to scores",muted);
        return;
    }
    constexpr float header = 103;
    label(16,header,10,"RANK",muted); label(58,header,10,"PILOT",muted);
    label(232,header,10,"SHIP / SETUP",muted);
    label(346,header,10,"STAGE",muted,false,UiAlign::Centre);
    label(432,header,10,"SCORE",muted,false,UiAlign::Right);
    if (board.rows.empty()) {
        const char* message = board.offline && !board.verified ? "Internet scores unavailable." :
                              board.verified ? "No scores for this selection." : "Loading scores...";
        label(224,145,14,message,ink,false,UiAlign::Centre);
    }
    if (cursor >= board.rows.size()) cursor = board.rows.empty() ? 0 : board.rows.size() - 1;
    for (size_t i=0; i<board.rows.size(); ++i) {
        const auto& row=board.rows[i]; const float dy=120+16*i;
        if (pause_board_open && i == cursor) ui_fill_rounded({x+8*u,y+(dy-7.5f)*u,432*u,15*u},2*u,SDL_FColor{.38f,.25f,.16f,1.f});
        label(16,dy,12,row.place,accent,true);
        const float pilot_size = std::min(12.f, 12.f*150*u/std::max(1.f,ui_text_width(12*u,row.pilot,true)));
        label(58,dy,pilot_size,row.pilot,ink,true);
        if (row.ship) ship_icon::draw(row.ship, x+214*u, y+(dy-6.5f)*u, u, [](const SDL_FRect& r, unsigned rgb) {
            SDL_SetRenderDrawColor(g_ren, rgb >> 16, (rgb >> 8) & 255, rgb & 255, 255);
            SDL_RenderFillRect(g_ren, &r);
        });
        std::string mode;
        if (row.scoring_mask == 0) mode = " / Fixes off";
        else if (row.scoring_mask == 7) mode = " / Fixes on";
        else if (row.scoring_mask > 0) {
            const char* names[] = {"Step", "Cap", "Stock"};
            mode = " / ";
            for (unsigned part = 0; part < 3; ++part) if (row.scoring_mask & (1 << part)) {
                if (mode.size() > 3) mode += "+";
                mode += names[part];
            }
        }
        const auto details = row.pending ? "Unverified" + mode :
            std::string(row.ship ? ship_labels[row.ship] : "?") + " / " +
            (row.slowdown ? "On" : "Off") + " / " + (row.level ? std::to_string(row.level) : "?") + mode;
        const float size = std::min(10.f, 10.f*100*u/std::max(1.f, ui_text_width(10*u, details, row.pending)));
        label(232,dy,size,details,row.pending ? accent : muted,row.pending);
        label(346,dy,11,row.stage ? std::to_string(row.stage) : "-", muted, false, UiAlign::Centre);
        label(432,dy,12,row.value,ink,true,UiAlign::Right);
    }
    label(16,280,10,pause_board_open && replay_status ? replay_status :
        board.offline && board.verified ? "Offline - last loaded scores" :
        pause_board_open && !board.rows.empty() ? "Up / Down: Pilots    Enter / A: Select" : "TheShmupDev",muted);
    if (pause_board_open && selected) {
        ui_fill_rounded({x,y,w,h},0,{0,0,0,.71f});
        ui_fill_rounded({x+61*u,y+91*u,326*u,123*u},4*u,panel);
        label(224,109,15,selected->pilot+"  ·  "+selected->value,ink,true,UiAlign::Centre);
        const auto reason = unavailable(*selected);
        label(224,132,11,replay_loading ? "Checking replay…" : reason ? reason :
              "Ends this run. Unsaved progress is lost.",muted,false,UiAlign::Centre);
        if (!replay_error.empty()) {
            const float size = std::min(10.f, 10.f*300*u/std::max(1.f,ui_text_width(10*u,replay_error,false)));
            label(224,153,size,replay_error,accent,false,UiAlign::Centre);
        } else if (!reason && !replay_loading) label(224,153,10,"Replay playback cannot submit a score.",muted,false,UiAlign::Centre);
        ui_fill_rounded({x+79*u,y+178*u,125*u,29*u},4*u,{.32f,.32f,.34f,1.f});
        label(141.5f,192,11,"Back  ·  Esc / B",ink,true,UiAlign::Centre);
        if (!reason && !replay_request.valid()) {
            ui_fill_rounded({x+244*u,y+178*u,125*u,29*u},4*u,gold);
            label(306.5f,192,11,"View Replay",panel,true,UiAlign::Centre);
        }
    }
}
} // namespace terra_scores
