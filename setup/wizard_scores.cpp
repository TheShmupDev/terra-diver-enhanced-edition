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
        next_score_check = retry_upload_at = 0;
        return true;
    } catch (const std::exception& e) {
        score_settings_error = e.what();
        return false;
    }
}

bool Wizard::pilot_linked() const {
    return has_local_pilot_link(files.home, pilot_profile.get("pilot", "id", ""),
                                 pilot_profile.get("pilot", "device", ""));
}

static bool valid_new_pilot_name(const std::string& name) {
    if (!valid_board_name(name)) return false;
    std::string canonical = name;
    for (auto& c : canonical) if ('A' <= c && c <= 'Z') c = char(c + ('a' - 'A'));
    return canonical.find_first_of("abcdefghijklmnopqrstuvwxyz0123456789") != std::string::npos &&
           canonical != "pilot name" && canonical != "your name" && canonical != "no pilot set up";
}

void Wizard::begin_native_pilot(const std::string& name) {
    if (pilot_link.valid() || !valid_new_pilot_name(name)) return;
    opening_pilot = false;
    creating_pilot = true;
    pilot_create_failed = false;
    rejected_pilot_name.clear();
    score_settings_error.clear();
    pilot_link = std::async(std::launch::async, create_native_pilot, files.home, name);
}

bool Wizard::sharing_scores() const {
    return pilot_linked() && !preferences.score_queue().empty();
}

void Wizard::share_scores_control(bool compact) {
    if (!pilot_linked()) return;
    bool enabled = sharing_scores();
    if (ImGui::Checkbox(tr("Share scores and replays", "スコアとリプレイを公開する"), &enabled))
        save_score_choice(enabled, preferences.leaderboard_name());
    body_text(tr("Publishes future eligible scores and replays under your pilot name.",
                 "今後の対象スコアとリプレイがパイロット名で公開されます。"), muted);
    if (compact && !score_settings_error.empty()) body_text(score_settings_error, error_color);
}

void Wizard::score_setup() {
    share_scores_control();
    if (pilot_linked() && preferences.score_queue().empty() &&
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
    ImGui::Spacing();
    pilot_status();
    pilot_name_input();
    pilot_controls();
    if (!score_upload_status.empty()) body_text(score_upload_status, muted);
    if (!score_settings_error.empty()) body_text(score_settings_error, error_color);
}

void Wizard::pilot_name_input() {
    if (pilot_linked() || !pairing_code.empty() || !pilot_profile.get("pilot", "id", "").empty()) return;
    const auto attempted = pilot_profile.get(native_pilot_section, "attempted_name", "");
    const bool matching_retry = !attempted.empty() && attempted == trim(pilot_name_draft);
    ImGui::BeginDisabled(creating_pilot || opening_pilot || matching_retry);
    body_text(tr("Pilot name", "パイロット名"));
    ImGui::SetNextItemWidth(std::min(330.f, ImGui::GetContentRegionAvail().x));
    if (ImGui::InputTextWithHint("##pilot-name", tr("Choose a name", "名前を入力"), pilot_name_draft, sizeof pilot_name_draft)) {
        if (attempted.empty()) {
            pilot_create_failed = false;
            score_settings_error.clear();
        }
    }
    ImGui::EndDisabled();
    const auto draft = trim(pilot_name_draft);
    if (score_settings_error.empty() && !draft.empty() && draft == rejected_pilot_name)
        body_text(tr("That name is taken. Choose another name.", "この名前は使われています。別の名前を入力してください。"), error_color);
    if (!draft.empty() && !valid_new_pilot_name(draft))
        body_text(tr("Choose your own name: up to 20 letters, numbers, spaces, dots, underscores or hyphens.",
                     "英数字、空白、ピリオド、下線、ハイフンを20文字まで使えます。"), error_color);
    if (!attempted.empty())
        body_text(std::string(tr("Retry with the same name: ", "同じ名前で再試行：")) + attempted, muted);
    else
        body_text(tr("This name, and eligible scores and replays from future runs, will be public.",
                     "入力した名前と、今後の対象スコア・リプレイが公開されます。"), muted);
}

static std::string pilot_url(const std::string& code, const std::string& name) {
    std::string url = "https://shmupdev.com/pilot#code=" + code + "&name=";
    // The validated pilot alphabet contains only URL-safe characters and spaces.
    for (char c : name) url += c == ' ' ? "%20" : std::string(1, c);
    return url;
}

void Wizard::pilot_status() {
    if (pilot_linked()) {
        body_text(std::string(tr("Linked as ", "連携済み：")) + preferences.leaderboard_name(), accent);
    } else {
        body_text(pairing_code.empty() ? tr("Not linked · Sharing is off", "未連携・公開はオフです")
                                : tr("Waiting for browser approval", "ブラウザーの承認待ち"), muted);
        if (local_pilot_runs && *local_pilot_runs && !preferences.score_queue().empty())
            body_text(std::to_string(*local_pilot_runs) +
                      tr(*local_pilot_runs == 1 ? " eligible run saved on this device." : " eligible runs saved on this device.",
                         "件の対象リプレイがこの端末に保存されています。"), muted);
    }
}

void Wizard::pilot_controls() {
    if (!pairing_code.empty()) {
        body_text("Match code " + pairing_code + " at shmupdev.com/pilot", muted);
        const auto name = pilot_browser_name.empty() ? preferences.leaderboard_name() : pilot_browser_name;
        if (button(tr("Open pilot page", "パイロットのページを開く"))) SDL_OpenURL(pilot_url(pairing_code, name).c_str());
    } else if (pilot_linked()) {
        if (pilot_profile.get("pilot", "device_owned", "") == "true") {
            body_text(tr("This online name cannot be changed yet.",
                         "オンライン名はまだ変更できません。"), muted);
            body_text(tr("Back up this profile. Your name alone cannot recover it.",
                         "名前だけでは復旧できません。このプロファイルを保管してください。"), muted);
        }
        else if (button(tr("Manage pilot and devices", "パイロットと端末を管理"))) SDL_OpenURL("https://shmupdev.com/pilot");
    } else {
        if (preferences.online_enabled("score_uploads"))
            body_text(tr("Link a pilot to upload your eligible runs. They wait here while you play offline.",
                         "パイロットを連携すると送信できます。オフライン中はこの端末に保存されます。"), muted);
        const auto draft = trim(pilot_name_draft);
        const auto attempted = pilot_profile.get(native_pilot_section, "attempted_name", "");
        const bool existing_owner = !pilot_profile.get("pilot", "id", "").empty();
        if (!existing_owner) {
            const auto* create = tr("Create pilot and share", "パイロットを作成して公開");
            const auto* retry = tr("Retry create and share", "作成と公開を再試行");
            const auto* working = tr("Creating pilot…", "パイロットを作成中…");
            const auto* label = creating_pilot ? working :
                (!attempted.empty() || pilot_create_failed) && rejected_pilot_name.empty() ? retry : create;
            const auto width = std::max({ImGui::CalcTextSize(create).x, ImGui::CalcTextSize(retry).x,
                ImGui::CalcTextSize(working).x}) + 2.f * ImGui::GetStyle().FramePadding.x;
            ImGui::BeginDisabled(pilot_link.valid() || !valid_new_pilot_name(draft) ||
                (!attempted.empty() && attempted != draft) || draft == rejected_pilot_name);
            if (button(label, true, {width, 40})) begin_native_pilot(draft);
            ImGui::EndDisabled();
            ImGui::Spacing();
        }
        ImGui::BeginDisabled(pilot_link.valid() || !attempted.empty());
        if (button(opening_pilot ? tr("Connecting…", "接続中…") : tr("Link an existing pilot", "既存のパイロットを連携"))) {
            pilot_browser_name.clear();
            opening_pilot = true;
            creating_pilot = false;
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
            if (creating_pilot) {
                auto profile = Preferences(files.home / "pilot.ini");
                const auto owner = profile.get("pilot", "id", "");
                if (!owner.empty() && owner != link.id)
                    throw std::runtime_error("This profile already belongs to another pilot.");
                if (link.id.empty() || !has_local_pilot_link(files.home, link.id, link.code))
                    throw std::runtime_error("The new pilot could not be verified. Retry the same name.");
                auto next = preferences;
                next.set("online", "board_name", link.name);
                next.set("replays", "pilot", link.name);
                next.save();
                profile.set("pilot", "id", link.id);
                profile.set("pilot", "device", link.code);
                profile.set("pilot", "device_owned", "true");
                profile.set(native_pilot_section, "code", "");
                profile.set(native_pilot_section, "attempted_name", "");
                profile.save();
                preferences = std::move(next);
                pilot_profile = std::move(profile);
                next_score_check = retry_upload_at = 0;
                score_settings_error.clear();
                save_score_choice(true, link.name);
            } else if (opening_pilot) {
                pilot_profile.set("pilot", "pending", link.code);
                pilot_profile.save();
                pairing_code = link.code;
                const auto name = pilot_browser_name.empty() ? preferences.leaderboard_name() : pilot_browser_name;
                SDL_OpenURL(pilot_url(link.code, name).c_str());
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
        } catch (const PilotCreateError& e) {
            pilot_profile = Preferences(files.home / "pilot.ini");
            pilot_create_failed = true;
            score_settings_error = e.what();
            if (e.issue == PilotCreateIssue::NameTaken) rejected_pilot_name = trim(pilot_name_draft);
            if (launcher_japanese) switch (e.issue) {
            case PilotCreateIssue::NameTaken:
                score_settings_error = "この名前は使われています。別の名前を入力してください。"; break;
            case PilotCreateIssue::Connection:
                score_settings_error = "接続できません。通信を確認して再試行してください。"; break;
            case PilotCreateIssue::Unavailable:
                score_settings_error = "現在は作成できません。公開はオフです。"; break;
            case PilotCreateIssue::Expired:
                score_settings_error = "期限が切れました。もう一度お試しください。"; break;
            case PilotCreateIssue::Limit:
                score_settings_error = "作成が混み合っています。時間をおいて再試行してください。"; break;
            case PilotCreateIssue::Unconfirmed:
                score_settings_error = "作成を確認できません。同じ名前で再試行してください。"; break;
            }
        } catch (const std::exception& e) {
            score_settings_error = e.what();
            if (creating_pilot) {
                pilot_create_failed = true;
                pilot_profile = Preferences(files.home / "pilot.ini");
            }
        }
        opening_pilot = creating_pilot = false;
        next_pilot_check = now + (pairing_code.empty() ? 60000 : 3000);
    }
    if (now < next_pilot_check) return;
    next_pilot_check = now + 3000;
    const auto code = pairing_code.empty() ? pilot_profile.get("pilot", "device", "") : pairing_code;
    if (!code.empty() && (!pairing_code.empty() || preferences.online_enabled("score_uploads")))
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
    local_pilot_runs.reset();
    if (queue.empty()) return;
    std::size_t found = 0;
    const bool can_upload = !score_upload.valid() && now >= retry_upload_at &&
                            !pilot_profile.get("pilot", "device", "").empty();
    fs::path upload;
    std::error_code error;
    for (fs::directory_iterator it(queue, error), end; !error && it != end; it.increment(error)) {
        auto file = it->path() / "run.tdr";
        if (!fs::is_regular_file(file, error)) { error.clear(); continue; }
        ++found;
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
    if (!error) local_pilot_runs = found;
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
