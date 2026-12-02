#include "wizard.h"
#include "wizard_widgets.h"
#include <chrono>
#include <algorithm>

namespace setup {
void Wizard::load_score_setup() {
    automatic_scores = preferences.ranked_by_default();
    SDL_strlcpy(board_name, preferences.leaderboard_name().c_str(), sizeof board_name);
    submit_score = preferences.online_enabled("score_uploads");
}

void Wizard::score_setup() {
    const bool first = preferences.get("online", "automatic_scores", "").empty();
    ImGui::SeparatorText("Leaderboard settings");
    ImGui::Checkbox("Online highscores", &automatic_scores);
    body_text("Send eligible scores and their replays to the public leaderboard. Turn this off to play locally.", muted);
    ImGui::TextUnformatted(automatic_scores ? "Leaderboard name" : "Leaderboard name (optional)");
    ImGui::SetNextItemWidth(-1);
    ImGui::InputTextWithHint("##board-name", "Your public nickname", board_name, sizeof board_name);
    const auto name = trim(board_name);
    const bool valid = valid_board_name(name) || (!automatic_scores && name.empty());
    if (!valid && !name.empty())
        body_text("Use up to 20 letters, numbers, spaces, dots, underscores or hyphens.", error_color);
    else if (first)
        body_text("You can change your name later in Replays → Leaderboard settings.", muted);
    const bool changed = first || automatic_scores != !preferences.score_queue().empty() ||
                         name != preferences.leaderboard_name();
    ImGui::BeginDisabled(!valid || !changed);
    if (button(first ? "Continue" : "Save settings", true)) {
        try {
            preferences.save_leaderboard_profile(automatic_scores, name);
            load_score_setup();

            error_message.clear();
            feedback = first ? "" : "Leaderboard settings saved.";
            next_score_check = 0;
        } catch (const std::exception& e) { error_message = e.what(); }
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
            score_notices.emplace_back("Highscore saved. Upload will retry when online.");
            next_score_check = now + 60000;
        } else {
            if (!result.error.empty()) score_notices.push_back(result.error);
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
        score_notices.emplace_back("Uploading highscore…");
        score_upload = std::async(std::launch::async, submit_pending_score, file, files.home / "settings.ini");
        break;
    }
}

void Wizard::poll_score_notices() {
    using namespace std::chrono_literals;
    const auto now = SDL_GetTicks();
    std::error_code error;
    if (now >= toast_until) {
        score_toast.clear();
        if (!score_notices.empty()) {
            score_toast = std::move(score_notices.front());
            score_notices.pop_front();
            toast_until = now + 4000;
            if (game_process && !game_notice_file.empty()) {
                try {
                    write_settings_file(game_notice_file, score_toast);
                } catch (const std::exception&) {
                    // Keep it for the launcher when the game returns.
                    feedback = score_toast;
                }
            }
        }
    }
    if (placement_request.valid()) {
        if (placement_request.wait_for(0ms) != std::future_status::ready) return;
        try {
            const auto message = placement_request.get();
            if (!message.empty()) {
                score_notices.push_back(message);
                fs::remove(placement_file, error);
            }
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
