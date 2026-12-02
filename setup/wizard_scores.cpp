#include "wizard.h"
#include "wizard_widgets.h"
#include <chrono>
#include <algorithm>

namespace setup {
// The numeric suffix makes accidental shared leaderboard names less common.
static std::string suggest_pilot() {
    static constexpr const char* callsigns[] = {"Cosmic", "Lunar", "Orbital", "Solar", "Turbo", "Silver",
        "Amber", "Nova", "Neon", "Crimson", "Golden", "Copper", "Stray", "Polar", "Lucky", "Silent"};
    static constexpr const char* craft[] = {"Comet", "Falcon", "Kestrel", "Wasp", "Heron", "Sparrow",
        "Badger", "Mantis", "Lynx", "Kite", "Raven", "Finch", "Orca", "Gecko", "Moth", "Swift"};
    return std::string(callsigns[SDL_rand(std::size(callsigns))]) + " " +
           craft[SDL_rand(std::size(craft))] + std::to_string(1000 + SDL_rand(9000));
}

void Wizard::load_score_setup() {
    automatic_scores = preferences.ranked_by_default();
    auto name = preferences.leaderboard_name();
    if (name.empty() && preferences.get("online", "automatic_scores", "").empty())
        name = valid_board_name(board_name) ? board_name : suggest_pilot();
    SDL_strlcpy(board_name, name.c_str(), sizeof board_name);
    submit_score = preferences.online_enabled("score_uploads");
}

bool Wizard::save_score_choice() {
    try {
        preferences.save_leaderboard_profile(automatic_scores, trim(board_name));
        load_score_setup();
        error_message.clear();
        next_score_check = 0;
        return true;
    } catch (const std::exception& e) {
        error_message = e.what();
        return false;
    }
}

bool Wizard::confirm_install_scores() {
    return has_arcade || has_saturn || !preferences.get("online", "automatic_scores", "").empty() ||
           save_score_choice();
}

void Wizard::score_choice() {
    if (valid_board_name(board_name) && ImGui::Checkbox("Online highscores", &automatic_scores)) {
        if (!save_score_choice()) load_score_setup();
    }
    if (automatic_scores && valid_board_name(board_name))
        body_text(std::string("Your eligible scores and replays will be public as ") + board_name + ".", muted);
}

void Wizard::score_setup() {
    const bool first = preferences.get("online", "automatic_scores", "").empty();
    ImGui::SeparatorText("Leaderboard settings");
    ImGui::Checkbox("Online highscores", &automatic_scores);
    body_text("Send eligible scores and their replays to the public leaderboard. Turn this off to play locally.", muted);
    ImGui::TextUnformatted(automatic_scores ? "Leaderboard name" : "Leaderboard name (optional)");
    ImGui::SetNextItemWidth(-1);
    if (pad_mode) {
        std::string label = std::string(*board_name ? board_name : "Enter name") + "###board-name";
        if (button(label.c_str(), false, {-1, 40})) {
            name_draft = board_name;
            editing_name = focus_content = true;
        }
    } else ImGui::InputTextWithHint("##board-name", "Your public nickname", board_name, sizeof board_name);
    if (button("Suggest another name", false))
        SDL_strlcpy(board_name, suggest_pilot().c_str(), sizeof board_name);
    const auto name = trim(board_name);
    const bool valid = valid_board_name(name) || (!automatic_scores && name.empty());
    if (!valid && name.empty())
        body_text("Enter a public name or turn off online highscores to continue.", muted);
    else if (!valid)
        body_text("Use up to 20 letters, numbers, spaces, dots, underscores or hyphens.", error_color);
    else if (first)
        body_text("You can change your name later in Replays → Leaderboard settings.", muted);
    const bool changed = first || automatic_scores != !preferences.score_queue().empty() ||
                         name != preferences.leaderboard_name();
    ImGui::BeginDisabled(!valid || !changed);
    if (button("Save settings", true) && save_score_choice()) {
        feedback = "Leaderboard settings saved.";
        if (first) focus_content = true;
    }
    ImGui::EndDisabled();
}

void Wizard::poll_scores() {
    using namespace std::chrono_literals;
    poll_score_notices();
    const auto now = SDL_GetTicks();
    if (score_upload.valid()) {
        if (score_upload.wait_for(0ms) != std::future_status::ready) return;
        auto result = score_upload.get();
        if (result.retry) {
            score_notices.push_back({score_notice::Icon::Retry, "Highscore saved. Upload will retry when online."});
            next_score_check = now + 60000;
        } else if (!result.error.empty()) {
            score_notices.push_back({score_notice::Icon::Error, result.error});
        }
    }
    if (now < next_score_check) return;
    next_score_check = now + 2000;
    const auto queue = preferences.score_queue();
    if (queue.empty()) return;
    std::error_code error;
    for (fs::directory_iterator it(queue, error), end; !error && it != end; it.increment(error)) {
        const auto file = it->path() / "run.tdr";
        if (!fs::is_regular_file(file, error)) { error.clear(); continue; }
        score_notices.push_back({score_notice::Icon::Upload, "Uploading highscore…"});
        score_upload = std::async(std::launch::async, submit_pending_score, file, files.home / "settings.ini");
        break;
    }
}

void Wizard::poll_score_notices() {
    using namespace std::chrono_literals;
    const auto now = SDL_GetTicks();
    std::error_code error;
    auto display = [&](const score_notice::Notice& message) {
        if (game_process) {
            if (fs::exists(game_notice_file, error)) return false;
            try {
                write_settings_file(game_notice_file, score_notice::encode(message));
            } catch (const std::exception&) {
                return false;
            }
        }
        score_toast = message;
        toast_until = now + 4000;
        return true;
    };
    if (now >= toast_until && !score_notices.empty() && display(score_notices.front()))
        score_notices.pop_front();
    if (placement_request.valid()) {
        if (now < toast_until || !score_notices.empty() ||
            placement_request.wait_for(0ms) != std::future_status::ready) return;
        try {
            const auto message = placement_request.get();
            if (!message.text.empty() && display(message))
                fs::remove(placement_file, error);
        } catch (const std::exception&) {
            next_placement_check = now + 60000;
        }
    }
    if (now < next_placement_check) return;
    next_placement_check = now + 5000;
    const auto dir = files.home / "score-receipts";
    std::vector<fs::path> pending;
    for (fs::directory_iterator it(dir, error), end; !error && it != end; it.increment(error)) {
        const auto path = it->path();
        const auto id = path.stem().string();
        if (path.extension() == ".pending" && id.size() == 32 &&
            id.find_first_not_of("0123456789abcdef") == id.npos) pending.push_back(path);
    }
    if (pending.empty()) return;
    std::sort(pending.begin(), pending.end());
    auto next = std::upper_bound(pending.begin(), pending.end(), placement_file);
    placement_file = next == pending.end() ? pending.front() : *next;
    placement_request = std::async(std::launch::async, fetch_score_placement, placement_file.stem().string());
}
}
