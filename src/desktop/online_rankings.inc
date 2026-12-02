// Presentation only. The local ranking and initials remain owned by the Sega game.
#include <memory>
#include <sstream>

namespace terra_scores {
constexpr const char* edition_keys[] = {"all", "saturn", "stv", "enhanced"};
constexpr const char* edition_labels[] = {"All editions", "Saturn", "ST-V", "Enhanced"};
constexpr const char* ship_keys[] = {"all", "toryu", "shiden", "hoga", "oubu"};
constexpr const char* ship_labels[] = {"All ships", "Toryu", "Shiden", "Hoga", "Obu"};

struct Score { std::string pilot, value; int edition, ship; };
struct Board {
    std::vector<Score> rows;
    Uint64 retry_at = 0;
    bool verified = false, offline = false;
};
static Board boards[std::size(edition_keys)][std::size(ship_keys)];
static int edition = 0, ship = 0;
static SDL_Process* process = nullptr;
static Board* fetching = nullptr;
static bool active = false, internet = false, manual = false;
static uint64_t entered = 0;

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
    if (!std::getline(lines, line) || (line != "TDS1" && line != "TDS2")) return false;
    std::vector<Score> rows;
    while (std::getline(lines, line)) {
        std::istringstream fields(line);
        std::string value, version, craft, pilot;
        if (!std::getline(fields, value, '\t') || !std::getline(fields, version, '\t') ||
            !std::getline(fields, craft, '\t') || !std::getline(fields, pilot) ||
            value.empty() || value.size() > 10 || value.find_first_not_of("0123456789") != value.npos ||
            (version != "0" && version != "1" && version != "2") || craft.size() != 1 || craft[0] < '0' || craft[0] > '4' ||
            pilot.empty() || pilot.size() > 20 || pilot.find_first_not_of(
                "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789 ._-") != pilot.npos || rows.size() == 10)
            return false;
        for (int i = int(value.size()) - 3; i > 0; i -= 3) value.insert(size_t(i), ",");
        rows.push_back({pilot, value, version[0] - '0', craft[0] - '0'});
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
    fetching->offline = status != 0 || !bytes || size > 2048 ||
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
    const auto url = std::string("https://shmupdev.com/api/leaderboard?format=2&edition=") +
                     edition_keys[edition] + "&ship=" + ship_keys[ship];
    const char* args[] = {curl.c_str(), "--disable", "--silent", "--fail", "--proto", "=https",
                          "--connect-timeout", "3", "--max-time", "6", "--max-filesize", "2048", url.c_str(), nullptr};
    process = SDL_CreateProcess(args, true);
    if (process) fetching = &board;
    else { board.offline = true; board.retry_at = SDL_GetTicks() + 15000; }
}

static bool handle(const SDL_Event& event) {
    if (g_menu_open || !active || !showing_rankings() || !g_settings.flag("online", "leaderboards")) return false;
    int action = 0;
    if (event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat) {
        if (event.key.scancode == SDL_SCANCODE_TAB) action = 1;
        if (event.key.scancode == SDL_SCANCODE_F3) action = 2;
        if (event.key.scancode == SDL_SCANCODE_F4) action = 3;
    } else if (event.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) {
        if (event.gbutton.button == SDL_GAMEPAD_BUTTON_RIGHT_STICK) action = 1;
        if (event.gbutton.button == SDL_GAMEPAD_BUTTON_LEFT_SHOULDER) action = 2;
        if (event.gbutton.button == SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER) action = 3;
    }
    if (!action || (!internet && action != 1)) return false;
    manual = true;
    if (action == 1) internet = !internet;
    if (action == 2) edition = (edition + 1) % std::size(edition_keys);
    if (action == 3) ship = (ship + 1) % 5;
    return true;
}

// The launcher owns uploads and verification polling while the game is running.
static void poll_score_toast() {
    static const char* file = SDL_getenv("TERRA_SCORE_TOAST");
    static Uint64 next_check = 0;
    if (!file || SDL_GetTicks() < next_check) return;
    next_check = SDL_GetTicks() + 250;
    const std::string_view name(file);
    if (name.size() < 16 || name.size() > 35 || name.substr(0, 11) != "score-toast-" ||
        name.substr(name.size() - 4) != ".txt" ||
        name.substr(11, name.size() - 15).find_first_not_of("0123456789") != name.npos) return;
    std::ifstream input(file, std::ios::binary);
    char message[257]{};
    if (!input) return;
    input.read(message, sizeof(message));
    const auto length = input.gcount();
    input.close();
    if (length > 0 && length < sizeof(message)) host_notify("Online highscore", message);
    std::remove(file);
}

static void draw() {
    poll_score_toast();
    poll_request();
    if (!showing_rankings() || sat_resuming() || !g_settings.flag("online", "leaderboards")) { active = false; return; }
    if (g_menu_open) return;
    const auto field = sat_vblanks();
    if (!active || field < entered) {
        active = true; manual = false; entered = field;
    }
    if (!manual) internet = ((field - entered) / 300) % 2 != 0;
    auto& board = boards[edition][ship];
    request(board);
    const float u = std::min(g_out_w / 480.f, g_out_h / 320.f);
    if (u <= 0) return;
    const SDL_FColor panel{.07f,.08f,.09f,.97f}, ink{.98f,.97f,.92f,1}, accent{1,.48f,.31f,1}, muted{.74f,.79f,.76f,1};
    const float mid = g_out_w * .5f;
    if (!internet) {
        const float bottom = g_out_h - 13*u;
        ui_fill_rounded({mid-105*u,bottom-9*u,210*u,18*u},4*u,panel);
        ui_text(mid,bottom,10*u,"Local scores   |   Tab / R3: Internet",ink,true);
        return;
    }
    const float w = 448*u, h = 296*u, x = mid - w/2, y = (g_out_h-h)/2;
    ui_fill_rounded({x,y,w,h},8*u,panel);
    auto label = [&](float dx,float dy,float size,const std::string& value, SDL_FColor color,bool bold=false,
                     UiAlign align=UiAlign::Left) { ui_text(x+dx*u,y+dy*u,size*u,value,color,bold,align); };
    label(16,19,19,"Internet leaderboard",ink,true);
    label(432,19,10,"Tab / R3: Local",muted,false,UiAlign::Right);
    label(16,43,11,std::string("F3 / LB: ") + edition_labels[edition],accent,true);
    label(226,43,11,std::string("F4 / RB: ") + ship_labels[ship],accent,true);
    label(16,66,10,"RANK",muted); label(58,66,10,"PILOT",muted);
    label(244,66,10,"SHIP / EDITION",muted); label(432,66,10,"SCORE",muted,false,UiAlign::Right);
    if (board.rows.empty()) {
        const char* message = board.offline && !board.verified ? "Internet scores unavailable." :
                              board.verified ? "No verified scores for this selection." : "Loading verified scores...";
        label(224,145,14,message,ink,false,UiAlign::Centre);
    }
    for (size_t i=0; i<board.rows.size(); ++i) {
        const auto& row=board.rows[i]; const float dy=88+18*i;
        label(16,dy,12,std::to_string(i+1),accent,true);
        const float pilot_size = std::min(12.f, 12.f*174*u/std::max(1.f,ui_text_width(12*u,row.pilot,true)));
        label(58,dy,pilot_size,row.pilot,ink,true);
        label(244,dy,10,std::string(row.ship ? ship_labels[row.ship] : "?") + " / " +
                         edition_labels[row.edition + 1],muted);
        label(432,dy,12,row.value,ink,true,UiAlign::Right);
    }
    label(16,280,10,board.offline && board.verified ? "Offline - last verified scores" : "TheShmupDev",muted);
}
} // namespace terra_scores
