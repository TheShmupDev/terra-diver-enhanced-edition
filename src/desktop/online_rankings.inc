// Presentation only. The local ranking and initials remain owned by the Sega game.
#include <memory>
#include <future>
#include "../../setup/replay_board.h"
#include "../../setup/leaderboard_compact.h"
#include "../../setup/system_curl.h"
#include "../../setup/replay_transport.h"
#include "../session_action.h"
#include <sstream>

#include "hud_text.inc"
#include "ship_icons.h"
static void notify_highscore(const score_notice::Notice& message, bool immediate = false);

namespace terra_scores {
constexpr auto& edition_keys = setup::board_edition_filters;
constexpr auto& edition_labels = setup::board_edition_labels;
constexpr const char* ship_keys[] = {"all", "toryu", "shiden", "hoga", "oubu"};
constexpr const char* ship_labels[] = {"All ships", "Toryu", "Shiden", "Hoga", "Obu"};

constexpr const char* timing_keys[] = {"all", "slowdown", "no-slowdown"};
constexpr const char* timing_labels[] = {"All", "On", "Off"};

constexpr const char* fixes_keys[] = {"off", "on"};
constexpr const char* fixes_labels[] = {"Original", "Fixed"};

using Score = setup::CompactScore;
struct Board {
    std::vector<Score> rows;
    Uint64 retry_at = 0;
    bool verified = false, offline = false;
};
static Board boards[std::size(edition_keys)][std::size(ship_keys)][std::size(timing_keys)][10][std::size(fixes_keys)];
#ifdef TERRA_STV
constexpr auto local_edition = setup::BoardEdition::Arcade;
#else
constexpr auto local_edition = setup::BoardEdition::Saturn;
#endif
static int edition = 0, ship = 0, timing = 0, difficulty = setup::standard_difficulty_choice, fixes = 0;
static bool fixes_help = false;
static SDL_Process* process = nullptr;
static Board* fetching = nullptr;
static int fetching_edition = 0;
static size_t cursor = 0;
// Six visible filters in reading order. A negative index focuses the pilot list.
static int filter_focus = -1;
static constexpr int filter_actions[] = {2, 3, 5, 6, 7, 8};
static std::optional<Score> selected;
static std::future<std::string> replay_request;
static bool replay_loading = false;
static std::string replay_error;
static const char* replay_status = nullptr;
static Board& current_board() { return boards[edition][ship][timing][difficulty][fixes]; }
static const char* unavailable(const Score& score) {
    if (score.pending) return "This score is still being verified.";
    if (score.edition == setup::BoardEdition::Unknown) return "The replay edition is unavailable.";
    if (score.edition != local_edition)
        return score.edition == setup::BoardEdition::Arcade ? "Open Arcade to watch this replay." :
                                                             "Open Saturn to watch this replay.";
    if (!terra_session::prepare_watch) return "Replay playback is unavailable in this session.";
    if (score.replay.empty()) return "No replay is available for this score.";
    return nullptr;
}
static void open_row(size_t at) {
    const auto& rows = current_board().rows;
    if (at >= rows.size()) return;
    cursor = at;
    filter_focus = -1;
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
            if (!setup::valid_compact_replay_id(id)) throw std::runtime_error("Invalid replay ID.");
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
        replay_error = terra_session::prepare_watch(bytes, selected->edition == setup::BoardEdition::Arcade, selected->level,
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

static bool read_board(const std::string& body, Board& board, int requested_edition) {
    if (!setup::read_compact_board(body, board.rows, requested_edition)) return false;
    board.verified = true;
    return true;
}

static void poll_request() {
    int status;
    if (!process || !SDL_WaitProcess(process, false, &status)) return;
    size_t size = 0;
    std::unique_ptr<void, decltype(&SDL_free)> bytes(SDL_ReadProcess(process, &size, &status), SDL_free);
    fetching->offline = setup::curl_exit_code(process, status) != 0 || !bytes || size > 2048 ||
                        !read_board(std::string(static_cast<const char*>(bytes.get()), size), *fetching, fetching_edition);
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
                     edition_keys[edition] + (edition == 0 ? "&board=combined" : "") + "&ship=" + ship_keys[ship] + "&settings=" + timing_keys[timing] +
                     "&difficulty=" + (difficulty ? std::to_string(setup::difficulty_for_request(difficulty, edition)) : "all");
    url += std::string("&scoring_modes=1&replay_ids=1&scoring_fixes=") + fixes_keys[fixes];
    const char* args[] = {curl.c_str(), "--disable", "--silent", "--fail", "--proto", "=https",
                          "--connect-timeout", "3", "--max-time", "6", "--max-filesize", "2048", url.c_str(), nullptr};
    process = setup::start_curl(args, true);
    if (process) { fetching = &board; fetching_edition = edition; }
    else { board.offline = true; board.retry_at = SDL_GetTicks() + 15000; }
}

static bool scores_held() {
    return SDL_GetKeyboardState(nullptr)[SDL_SCANCODE_TAB] ||
           std::any_of(g_pads.begin(), g_pads.end(), [](const OpenPad& pad) {
               return SDL_GetGamepadButton(pad.pad, SDL_GAMEPAD_BUTTON_RIGHT_STICK);
           });
}

static void navigate(int dx, int dy, bool repeating) {
    if (selected || fixes_help) return;
    const auto size = current_board().rows.size();
    if (filter_focus >= 0) {
        if (dx) filter_focus = (filter_focus / 2) * 2 + int(dx > 0);
        if (dy) {
            const int next = filter_focus + dy * 2;
            if (next >= int(std::size(filter_actions)) && size) { filter_focus = -1; cursor = 0; }
            else if (next >= 0 && next < int(std::size(filter_actions))) filter_focus = next;
        }
    } else if (dy) {
        if (dy < 0 && !cursor) filter_focus = 4;
        else if (!size) filter_focus = 0;
        else cursor = size_t(std::clamp(int(cursor) + dy, 0, int(size) - 1));
    } else if (dx && !repeating) {
        const int count = int(std::size(timing_keys));
        timing = (timing + count + dx) % count;
        cursor = 0;
    }
    replay_status = nullptr;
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
        if (selected) { confirm_replay(); return true; }
        if (fixes_help) return true;
        if (filter_focus < 0) {
            if (current_board().rows.empty()) filter_focus = 0;
            else open_row(cursor);
            return true;
        }
        action = filter_actions[filter_focus];
    }
    if (pause_board_open && !selected && !fixes_help) {
        int delta = 0;
        if (filter_focus >= 0 && event.type == SDL_EVENT_KEY_DOWN &&
            (event.key.scancode == SDL_SCANCODE_LEFT || event.key.scancode == SDL_SCANCODE_RIGHT)) {
            navigate(event.key.scancode == SDL_SCANCODE_RIGHT ? 1 : -1, 0, event.key.repeat);
            return true;
        }
        if (event.type == SDL_EVENT_KEY_DOWN)
            delta = int(event.key.scancode == SDL_SCANCODE_DOWN) - int(event.key.scancode == SDL_SCANCODE_UP);
        else if (event.type == SDL_EVENT_MOUSE_WHEEL)
            delta = event.wheel.y > 0 ? -1 : event.wheel.y < 0 ? 1 : 0;
        if (delta) {
            navigate(0, delta, false);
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
    if (fixes_help && action != 1 && action != 8) action = 0;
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
        else { pause_board_open = false; filter_focus = -1; }
        return true;
    }
    if (!pause_board_open && !scores_held()) return false;
    cursor = 0;
    replay_status = nullptr;
    if (action == 2) {
        const auto previous = edition;
        edition = (edition + 1) % std::size(edition_keys);
        difficulty = setup::transfer_difficulty_choice(difficulty, previous, edition);
    }
    if (action == 3) ship = (ship + 1) % std::size(ship_keys);
    if (action == 6) difficulty = (difficulty + 1) % (edition == 0 ? 10 : 9);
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
    // A credit saved on exit is displayed by the launcher after this process
    // stops. Share the resident tiles once through its private session path.
    static bool shared_font = false;
    if (!shared_font && !terra_replay::score_queue.empty()) {
        if (const auto* font = hud_text::original_font()) {
            shared_font = true;
            if (auto* out = std::fopen((std::string(file) + ".hud").c_str(), "wbx")) {
                std::fwrite(font->data(), 1, font->size(), out);
                std::fclose(out);
            }
        }
    }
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
    hud_text::original_font(); // Cache before the game switches scenes during the lookup.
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
    const auto* pad = open_pad(controls::last_pad);
    const auto shortcut = [&](SDL_GamepadButton button, const char* key) -> std::string {
        return pad ? controls::face_name(pad, button) : key;
    };
    const std::string back = shortcut(SDL_GAMEPAD_BUTTON_EAST, "Esc") + "  Back";
    const std::string select = shortcut(SDL_GAMEPAD_BUTTON_SOUTH, "Enter");
    label(16,19,19,fixes_help ? "Scoring fixes" : "Online leaderboard",ink,true);
    label(432,19,10,pause_board_open ? back : pad ? "Release R3 for local scores" : "Release Tab for local scores",
          muted,false,UiAlign::Right);
    if (fixes_help) {
        label(16,59,13,"Fixed scoring restores the skipped bomb bonuses.",ink);
        label(16,83,13,"Each bonus stops at 32,000 points. You can carry",ink);
        label(16,105,13,"more than seven bombs.",ink);
        if (edition != 2) label(16,146,11,"Some older Arcade runs used only a subset of the fixes.",muted);
        if (!pause_board_open) label(16,280,10,pad ? "L3  Back to scores" : "F1  Back to scores",muted);
        return;
    }
    const auto level = edition == 0 ? std::string(setup::combined_difficulties[difficulty]) :
                                      difficulty ? "Difficulty " + std::to_string(difficulty) : "Any difficulty";
    auto filter = [&](int index, const std::string& value, const std::string& key) {
        const int left = index % 2 ? 230 : 11, top = 34 + 20 * (index / 2);
        const bool focused = pause_board_open && !fixes_help && filter_focus == index;
        if (focused) ui_fill_rounded({x+(left-1)*u,y+(top-1)*u,208*u,20*u},2*u,gold);
        ui_fill_rounded({x+left*u,y+top*u,206*u,18*u},2*u,focused ? focus : field);
        const float space = 187*u - ui_text_width(9*u, key, true);
        const float size = std::min(11.f, 11.f * space / std::max(1.f, ui_text_width(11*u, value, true)));
        label(left+6,top+9,size,value,ink,true);
        label(left+200,top+9,9,key,accent,true,UiAlign::Right);
    };
    filter(0,edition_labels[edition],pad ? "LB / L1" : "F3");
    filter(1,ship_labels[ship],pad ? "RB / R1" : "F4");
    filter(2,std::string("Slowdown  ·  ") + timing_labels[timing],filter_focus >= 0 ? select : "← →");
    filter(3,level,shortcut(SDL_GAMEPAD_BUTTON_NORTH, "F5"));
    filter(4,std::string("Scoring  ·  ") + fixes_labels[fixes],shortcut(SDL_GAMEPAD_BUTTON_WEST, "F6"));
    filter(5,"About scoring fixes", pad ? "L3" : "F1");
    constexpr float header = 103;
    label(16,header,10,"RANK",muted); label(58,header,10,"PILOT",muted);
    label(166,header,10,"EDITION",muted);
    label(232,header,10,"SHIP / SETUP",muted);
    label(346,header,10,"STAGE",muted,false,UiAlign::Centre);
    label(432,header,10,"SCORE",muted,false,UiAlign::Right);
    if (board.rows.empty()) {
        const char* message = board.offline && !board.verified ? (edition == 0 ?
            "All editions unavailable. Select Arcade or Saturn." : "Internet scores unavailable.") :
                              board.verified ? "No scores for this selection." : "Loading scores...";
        label(224,145,14,message,ink,false,UiAlign::Centre);
    }
    if (cursor >= board.rows.size()) cursor = board.rows.empty() ? 0 : board.rows.size() - 1;
    for (size_t i=0; i<board.rows.size(); ++i) {
        const auto& row=board.rows[i]; const float dy=120+16*i;
        if (pause_board_open && filter_focus < 0 && i == cursor) ui_fill_rounded({x+8*u,y+(dy-7.5f)*u,432*u,15*u},2*u,focus);
        if (pause_board_open && filter_focus < 0 && i == cursor) ui_fill_rounded({x+8*u,y+(dy-7.5f)*u,2*u,15*u},0,gold);
        label(16,dy,12,row.place,accent,true);
        const float pilot_size = std::min(12.f, 12.f*100*u/std::max(1.f,ui_text_width(12*u,row.pilot,true)));
        label(58,dy,pilot_size,row.pilot,ink,true);
        label(166,dy,10,setup::board_edition_name(row.edition),muted);
        if (row.ship) ship_icon::draw(row.ship, x+214*u, y+(dy-6.5f)*u, u, [](const SDL_FRect& r, unsigned rgb) {
            SDL_SetRenderDrawColor(g_ren, rgb >> 16, (rgb >> 8) & 255, rgb & 255, 255);
            SDL_RenderFillRect(g_ren, &r);
        });
        std::string mode;
        if (row.scoring_mask == 0) mode = " / Original";
        else if (row.scoring_mask == 7) mode = " / Fixed";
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
            (row.slowdown ? "On" : "Off") + " / Lv " + (row.level ? std::to_string(row.level) : "?") + mode;
        const float size = std::min(10.f, 10.f*100*u/std::max(1.f, ui_text_width(10*u, details, row.pending)));
        label(232,dy,size,details,row.pending ? accent : muted,row.pending);
        label(346,dy,11,row.stage ? std::to_string(row.stage) : "-", muted, false, UiAlign::Centre);
        label(432,dy,12,row.value,ink,true,UiAlign::Right);
    }
    label(16,280,10,pause_board_open && replay_status ? replay_status :
        board.offline && board.verified ? "Offline - last loaded scores" :
        pause_board_open && filter_focus >= 0 ? "↑↓ ←→  Choose filter     " + select + "  Select" :
        pause_board_open ? (board.rows.empty() ? "↑↓  Choose filter" : "↑↓  Pilots and filters     " + select + "  Select") : edition == 0 ? "Edition rules and difficulty differ." : "TheShmupDev",muted);
    if (pause_board_open && selected) {
        ui_fill_rounded({x,y,w,h},0,{0,0,0,.71f});
        ui_fill_rounded({x+61*u,y+91*u,326*u,123*u},4*u,panel);
        label(224,109,15,selected->pilot+"  ·  "+setup::board_edition_name(selected->edition)+"  ·  "+selected->value,ink,true,UiAlign::Centre);
        const auto reason = unavailable(*selected);
        label(224,132,11,replay_loading ? "Checking replay…" : reason ? reason :
              "Ends this run. Unsaved progress is lost.",muted,false,UiAlign::Centre);
        if (!replay_error.empty()) {
            const float size = std::min(10.f, 10.f*300*u/std::max(1.f,ui_text_width(10*u,replay_error,false)));
            label(224,153,size,replay_error,accent,false,UiAlign::Centre);
        } else if (!reason && !replay_loading) label(224,153,10,"Replay playback cannot submit a score.",muted,false,UiAlign::Centre);
        ui_fill_rounded({x+79*u,y+178*u,125*u,29*u},4*u,{.32f,.32f,.34f,1.f});
        label(141.5f,192,11,back,ink,true,UiAlign::Centre);
        if (!reason && !replay_request.valid()) {
            ui_fill_rounded({x+244*u,y+178*u,125*u,29*u},4*u,gold);
            label(306.5f,192,11,select + "  View replay",panel,true,UiAlign::Centre);
        }
    }
}
} // namespace terra_scores
