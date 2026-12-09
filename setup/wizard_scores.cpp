#include "wizard.h"
#include "../src/replay.h"
#include "wizard_widgets.h"
#include <chrono>

namespace setup {
bool Wizard::save_score_choice(bool enabled, const std::string& name) {
    try {
        preferences.save_leaderboard_profile(enabled, name);
        submit_score = preferences.online_enabled("score_uploads");
        score_settings_error.clear();
        next_score_check = retry_upload_at = 0;
        return true;
    } catch (const std::exception& e) {
        score_settings_error = e.what();
        return false;
    }
}

void Wizard::score_setup() {
    bool enabled = !preferences.score_queue().empty();
    std::string name = preferences.leaderboard_name();
    body_text(tr("Sharing posts eligible scores and replays publicly under your pilot name.",
                 "共有すると、対象のスコアとリプレイがパイロット名で公開されます。"), muted);
    if (ImGui::Checkbox(tr("Share scores and replays", "スコアとリプレイを公開する"), &enabled)) {
        if (enabled && name.empty()) name = suggest_pilot();
        if (!save_score_choice(enabled, name)) enabled = !enabled;
    }
    if (preferences.score_queue().empty() &&
        ImGui::CollapsingHeader(tr("Upload options", "アップロード設定"))) {
        auto online_toggle = [&](const char *label, const char *key) {
            bool enabled = preferences.online_enabled(key);
            if (ImGui::Checkbox(label, &enabled)) {
                save_preference("online", key, enabled ? "true" : "false");
                submit_score = preferences.online_enabled("score_uploads");
            }
        };
        online_toggle(tr("Allow replay uploads", "リプレイの送信を許可"), "replay_uploads");
            ImGui::BeginDisabled(!preferences.online_enabled("replay_uploads"));
        online_toggle(tr("Allow score uploads", "スコアの送信を許可"), "score_uploads");
        ImGui::EndDisabled();
    }
    if (preferences.online_enabled("score_uploads") || !pilot_profile.get("pilot", "device", "").empty()) pilot_controls();
    if (!score_upload_status.empty()) body_text(score_upload_status, muted);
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
        body_text(tr("Link a pilot to upload your eligible runs. They wait here while you play offline.",
                     "パイロットを連携すると送信できます。オフライン中はこの端末に保存されます。"), muted);
        ImGui::BeginDisabled(pilot_link.valid());
        if (button(opening_pilot ? tr("Connecting…", "接続中…") : tr("Create or link pilot", "パイロットを作成・連携"), true)) {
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
                    next_score_check = retry_upload_at = 0;
                }
                if (preferences.leaderboard_name() != link.name) {
                    auto next = preferences;
                    next.set("online", "board_name", link.name);
                    next.set("replays", "pilot", link.name);
                    next.save();
                    preferences = std::move(next);
                    next_score_check = retry_upload_at = 0;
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
    if (score_rank.valid() && score_rank.wait_for(0ms) == std::future_status::ready)
        score_notices.push_back(score_rank.get());
    poll_score_notices();
    const auto now = SDL_GetTicks();
    if (score_upload.valid() && score_upload.wait_for(0ms) == std::future_status::ready) {
        auto result = score_upload.get();
        score_upload_status = result.error;
        if (result.retry) {
            score_upload_status = "Score saved. Upload will retry when online.";
            retry_upload_at = now + 60000;
        }
    }
    if (now < next_score_check) return;
    next_score_check = now + 2000;
    const auto queue = preferences.score_queue();
    if (queue.empty()) return;
    const bool can_upload = !score_upload.valid() && now >= retry_upload_at &&
                            !pilot_profile.get("pilot", "device", "").empty();
    fs::path upload;
    std::error_code error;
    for (fs::directory_iterator it(queue, error), end; !error && it != end; it.increment(error)) {
        auto file = it->path() / "run.tdr";
        if (!fs::is_regular_file(file, error)) { error.clear(); continue; }
        const auto points = terra_replay::reported_score(file);
        const auto name = it->path().filename().string();
        const bool on_exit = name.size() >= 5 && name.compare(name.size() - 5, 5, "-exit") == 0;
        if (points && on_exit) {
            if (score_rank.valid()) continue;
            // The engine presents credits completed during play. The launcher owns credits saved on exit.
            // Claim the latter once, even across offline retries or a launcher restart.
            const auto claimed = queue / (name + "-shown");
            fs::rename(file.parent_path(), claimed, error);
            if (error) { error.clear(); continue; }
            file = claimed / file.filename();
            char header[11];
            std::ifstream replay(file, std::ios::binary);
            if (replay.read(header, sizeof header)) {
                const bool enhanced = header[5] & terra_replay::Enhanced;
                const bool arcade = header[5] & terra_replay::Arcade;
                const auto version = uint8_t(header[4]);
                const int scoring_mask = arcade && enhanced && version == 2 ? uint8_t(header[10]) & 7
                                       : !arcade && version == 4 ? 7 : 0;
                score_rank = std::async(std::launch::async, live_rank_notice, points, terra_replay::reported_ship(file),
                                        preferences.leaderboard_name(), enhanced, arcade,
                                        terra_replay::reported_difficulty(file), scoring_mask);
                continue;
            }
        }
        if (can_upload && upload.empty()) upload = file;
    }
    if (!upload.empty())
        score_upload = std::async(std::launch::async, submit_pending_score, upload, files.home / "settings.ini");
}

void Wizard::poll_score_notices() {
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
}
}
