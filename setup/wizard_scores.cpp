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
    if (preferences.score_queue().empty()) {
        auto online_toggle = [&](const char *label, const char *key) {
            bool enabled = preferences.online_enabled(key);
            if (ImGui::Checkbox(label, &enabled)) {
                save_preference("online", key, enabled ? "true" : "false");
                submit_score = preferences.online_enabled("score_uploads");
            }
        };
        online_toggle("Allow replay uploads", "replay_uploads");
        ImGui::SameLine(200);
        ImGui::BeginDisabled(!preferences.online_enabled("replay_uploads"));
        online_toggle("Allow score uploads", "score_uploads");
        ImGui::EndDisabled();
    }
    if (preferences.online_enabled("score_uploads") || !pilot_profile.get("pilot", "device", "").empty()) pilot_controls();
    if (!score_settings_error.empty()) body_text(score_settings_error, error_color);
}

static std::string pilot_url(const std::string& code, const std::string& name) {
    std::string url = "https://shmupdev.com/pilot#code=" + code + "&name=";
    // The validated pilot alphabet contains only URL-safe characters and spaces.
    for (char c : name) url += c == ' ' ? "%20" : std::string(1, c);
    return url;
}

void Wizard::pilot_controls() {
    const auto device = pilot_profile.get("pilot", "device", "");
    if (!pairing_code.empty()) {
        body_text("Match code " + pairing_code + " at shmupdev.com/pilot", accent);
        if (button("Open pilot page")) SDL_OpenURL(pilot_url(pairing_code, preferences.leaderboard_name()).c_str());
    } else if (!device.empty()) {
        body_text("Playing as " + preferences.leaderboard_name(), accent);
        if (button("Manage pilot and devices")) SDL_OpenURL("https://shmupdev.com/pilot");
    } else {
        body_text("Link once to upload your scores. You can play while your scores wait.", muted);
        ImGui::BeginDisabled(pilot_link.valid());
        if (button(opening_pilot ? "Connecting…" : "Create or link pilot", true)) {
            opening_pilot = true;
            score_settings_error.clear();
            pilot_link = std::async(std::launch::async, begin_pilot_link, files.home);
        }
        ImGui::EndDisabled();
    }
}

void Wizard::poll_pilot() {
    using namespace std::chrono_literals;
    const auto now = SDL_GetTicks();
    if (pilot_link.valid()) {
        if (pilot_link.wait_for(0ms) != std::future_status::ready) return;
        try {
            const auto link = pilot_link.get();
            if (opening_pilot) {
                pilot_profile.set("pilot", "pending", link.code);
                pilot_profile.save();
                pairing_code = link.code;
                SDL_OpenURL(pilot_url(link.code, preferences.leaderboard_name()).c_str());
            } else if (link.expired) {
                pairing_code.clear();
                pilot_profile.set("pilot", "pending", "");
                pilot_profile.set("pilot", "device", "");
                pilot_profile.save();
                score_settings_error = "Link expired or revoked. Create a new link to upload saved scores.";
            } else if (!link.id.empty()) {
                const auto owner = pilot_profile.get("pilot", "id", "");
                if (!owner.empty() && owner != link.id) {
                    pilot_profile.set("pilot", "pending", "");
                    pilot_profile.save();
                    pairing_code.clear();
                    throw std::runtime_error("This profile belongs to another pilot. Link the original account to keep its scores together.");
                }
                if (pilot_profile.get("pilot", "device", "") != link.code) {
                    pilot_profile.set("pilot", "device", link.code);
                    pilot_profile.set("pilot", "id", link.id);
                    pilot_profile.set("pilot", "pending", "");
                    pilot_profile.save();
                    next_score_check = 0;
                }
                if (preferences.leaderboard_name() != link.name) {
                    auto next = preferences;
                    next.set("online", "board_name", link.name);
                    next.set("replays", "pilot", link.name);
                    next.save();
                    preferences = std::move(next);
                    next_score_check = 0;
                }
                pairing_code.clear();
                score_settings_error.clear();
            }
        } catch (const std::exception& e) { score_settings_error = e.what(); }
        opening_pilot = false;
        next_pilot_check = now + (pairing_code.empty() ? 60000 : 3000);
    }
    if (now < next_pilot_check) return;
    next_pilot_check = now + 3000;
    const auto code = pairing_code.empty() ? pilot_profile.get("pilot", "device", "") : pairing_code;
    if (!code.empty() && preferences.online_enabled("score_uploads"))
        pilot_link = std::async(std::launch::async, check_pilot_link, files.home, code);
}

void Wizard::poll_scores() {
    using namespace std::chrono_literals;
    poll_pilot();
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
    if (queue.empty() || pilot_profile.get("pilot", "device", "").empty()) return;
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
                    score_notices.push_back(board.record(points, terra_replay::reported_ship(file)));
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
