#include "wizard.h"
#include "../src/replay.h"
#include "wizard_widgets.h"
#include <chrono>
#include <algorithm>

namespace setup {
bool Wizard::save_score_choice(bool enabled, const std::string& name) {
    try {
        preferences.save_leaderboard_profile(enabled, name);
        submit_score = preferences.online_enabled("score_uploads");
        score_settings_error.clear();
        next_score_check = 0;
        return true;
    } catch (const std::exception& e) {
        score_settings_error = e.what();
        return false;
    }
}

void Wizard::score_setup() {
    bool enabled = !preferences.score_queue().empty();
    std::string name = preferences.leaderboard_name();
    if (ImGui::Checkbox("Online highscores", &enabled)) {
        if (enabled && name.empty()) name = suggest_pilot();
        if (!save_score_choice(enabled, name)) enabled = !enabled;
    }
    if (enabled) {
        body_text("Eligible scores and replays are shared under your public name.", muted);
        const auto label = "Edit name  ·  " + name + "###board-name";
        if (button(label.c_str(), false)) {
            name_draft = name;
            editing_name = focus_content = true;
        }
    }
    if (!score_settings_error.empty()) body_text(score_settings_error, error_color);
}

void Wizard::name_editor() {
    constexpr size_t max_name_length = 20;
    ImGui::SeparatorText("Leaderboard name");
    bool enter = false;
    if (pad_mode) {
        body_text(name_draft.empty() ? "Choose letters for your public name." : name_draft);
        ImGui::SameLine();
        ImGui::TextDisabled("(%zu / %zu)", name_draft.size(), max_name_length);
        const char* letters = upper_case ? "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789._-" :
                                          "abcdefghijklmnopqrstuvwxyz0123456789._-";
        const float gap = ImGui::GetStyle().ItemSpacing.x;
        const float w = (ImGui::GetContentRegionAvail().x - 9 * gap) / 10;
        for (int i = 0; letters[i]; ++i) {
            if (i % 10) ImGui::SameLine();
            const char key[] = {letters[i], 0};
            ImGui::PushID(i);
            if (button(key, false, {w, 39}) && name_draft.size() < max_name_length)
                name_draft += letters[i];
            ImGui::PopID();
        }
        if (button(upper_case ? "Lowercase###case" : "Uppercase###case")) upper_case = !upper_case;
        ImGui::SameLine();
        if (button("Space") && name_draft.size() < max_name_length) name_draft += ' ';
        ImGui::SameLine();
        if (button("Delete") && !name_draft.empty()) name_draft.pop_back();
    } else {
        char input[max_name_length + 1];
        SDL_strlcpy(input, name_draft.c_str(), sizeof input);
        ImGui::SetNextItemWidth(-1);
        enter = ImGui::InputTextWithHint("##board-name", "Your public nickname", input, sizeof input,
                                         ImGuiInputTextFlags_EnterReturnsTrue);
        name_draft = input;
    }
    if (button("Suggest another name")) name_draft = suggest_pilot();
    const auto name = trim(name_draft);
    const bool valid = valid_board_name(name);
    if (!valid) body_text("Use 1–20 letters, numbers, spaces, dots, underscores or hyphens.", muted);
    ImGui::BeginDisabled(!valid);
    if ((button("Save name", true) || (enter && valid)) && save_score_choice(true, name)) {
        editing_name = false;
        focus_content = true;
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (button("Cancel")) { editing_name = false; focus_content = true; }
    if (!score_settings_error.empty()) body_text(score_settings_error, error_color);
}

void Wizard::poll_scores() {
    using namespace std::chrono_literals;
    poll_score_notices();
    const auto now = SDL_GetTicks();
    if (score_upload.valid()) {
        if (score_upload.wait_for(0ms) != std::future_status::ready) return;
        auto result = score_upload.get();
        if (result.retry) {
            score_notices.push_back({score_notice::Icon::Retry, "Score saved. Upload will retry when online."});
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
        const auto points = terra_replay::reported_score(file);
        const auto name = it->path().filename().string();
        const bool on_exit = name.size() >= 5 && name.compare(name.size() - 5, 5, "-exit") == 0;
        if (points && (!game_process || on_exit)) {
            char header[6];
            std::ifstream replay(file, std::ios::binary);
            if (replay.read(header, sizeof header)) {
                const auto edition = header[5] & terra_replay::Enhanced ? "enhanced" :
                                     header[5] & terra_replay::Arcade ? "stv" : "saturn";
                try {
                    auto board = load_rank_estimate(files.home, edition, preferences.leaderboard_name(), true);
                    score_notices.push_back(board.record(points));
                } catch (const std::exception&) {
                    score_notices.push_back({score_notice::Icon::Place, "Estimated rank unavailable · " + score_notice::pending(points).text});
                }
            }
        }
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
        toast_until = now + 1000 * score_notice::display_seconds(message.icon);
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
