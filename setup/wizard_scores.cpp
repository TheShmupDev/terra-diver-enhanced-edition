#include "wizard.h"
#include "../src/replay.h"
#include "wizard_widgets.h"
#include "../src/desktop/launcher_menu.h"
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

bool Wizard::pilot_linked() const {
    return has_local_pilot_link(files.home, pilot_profile.get("pilot", "id", ""),
                                 pilot_profile.get("pilot", "device", ""));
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
    ImGui::Spacing();
    pilot_status();
    pilot_name_input();
    pilot_controls();
    if (!score_upload_status.empty()) body_text(score_upload_status, muted);
    if (!score_settings_error.empty()) body_text(score_settings_error, error_color);
}

void Wizard::pilot_name_input() {
    const bool setup = page == Page::OnlineSetup;
    if (pilot_linked() || (!setup && !pairing_code.empty())) return;
    const auto* label = setup ? tr("Name for a new pilot", "新しいパイロット名")
                              : tr("Name for a new pilot (optional)", "新しいパイロット名（任意）");
    const bool inline_name = setup &&
        ImGui::GetContentRegionAvail().x >= ImGui::CalcTextSize(label).x + 205.f;
    if (inline_name) ImGui::AlignTextToFramePadding();
    body_text(label);
    if (inline_name) ImGui::SameLine();
    ImGui::SetNextItemWidth(std::min(330.f, ImGui::GetContentRegionAvail().x));
    if (setup && onboarding_focus_name) {
        ImGui::SetKeyboardFocusHere();
        ImGui::SetNavCursorVisible(true);
        onboarding_focus_name = false;
    }
    const bool highlight = setup && onboarding_name_required && !valid_board_name(trim(pilot_name_draft));
    if (highlight) {
        ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.f);
        ImGui::PushStyleColor(ImGuiCol_Border, error_color);
    }
    ImGui::InputTextWithHint("##pilot-name", tr("Pilot name", "パイロット名"), pilot_name_draft, sizeof pilot_name_draft);
    if (highlight) {
        ImGui::PopStyleColor();
        ImGui::PopStyleVar();
    }
    const auto draft = trim(pilot_name_draft);
    if (!draft.empty() && !valid_board_name(draft))
        body_text(tr("Use up to 20 letters, numbers, spaces, dots, underscores or hyphens.",
                     "英数字、空白、ピリオド、下線、ハイフンを20文字まで使えます。"), error_color);
    else if (setup && onboarding_name_required && draft.empty())
        body_text(tr("Enter a pilot name to turn on sharing.", "共有するにはパイロット名を入力してください。"), error_color);
    else if (setup) onboarding_name_required = false;
    else body_text(tr("Finish with a passkey and approve this launcher in your browser.",
                      "ブラウザーでパスキーを使い、このランチャーを承認します。"), muted);
    ImGui::Spacing();
}

void Wizard::complete_online_setup(bool share) {
    auto name = preferences.leaderboard_name();
    if (share && name.empty()) name = trim(pilot_name_draft);
    if (share && !valid_board_name(name)) {
        onboarding_name_required = onboarding_focus_name = true;
        return;
    }
    try {
        auto next = preferences;
        next.set("online", "launcher_setup", "complete");
        if (share) {
            next.save_leaderboard_profile(true, name);
        } else next.save();
        preferences = std::move(next);
        submit_score = preferences.online_enabled("score_uploads");
        next_score_check = retry_upload_at = 0;
        score_settings_error.clear();
    } catch (const std::exception& e) {
        score_settings_error = e.what();
        if (share) return;
    }
    onboarding_share = onboarding_name_required = onboarding_focus_name = false;
    show_page(Page::Files);
    if (!share) feedback = tr("You can set up a pilot later in Leaderboards → Pilot.",
                             "パイロットはランキングの設定から後で連携できます。");
    else if (!pilot_linked()) feedback = tr("You can play now. Eligible runs stay on this device until you link a pilot in Leaderboards → Pilot.",
                                            "すぐに遊べます。ランキングでパイロットを連携するまで、対象のリプレイはこの端末に保存されます。");
}

void Wizard::online_setup() {
    ImGui::SeparatorText(tr("Online leaderboards (optional)", "オンラインランキング（任意）"));
    body_text(tr("Continuing with sharing on makes eligible scores and replays public under your pilot name after you link a pilot.",
                 "共有をオンにして進むと、連携後に対象のスコアとリプレイがパイロット名で公開されます。"), muted);
    if (terra_launcher::play_button(tr("Skip for now", "今はスキップ"), {0, 38.f})) {
        complete_online_setup(false);
        return;
    }
    ImGui::SameLine();
    if (button(tr("Continue to Files", "ファイル設定へ進む"), false, {0, 38.f})) {
        complete_online_setup(onboarding_share);
        if (page == Page::Files) return;
    }
    ImGui::Checkbox(tr("Share scores and replays", "スコアとリプレイを公開する"), &onboarding_share);
    if (onboarding_share) {
        ImGui::SameLine(0.f, 16.f);
        ImGui::AlignTextToFramePadding();
        pilot_status();
        ImGui::Spacing();
        pilot_name_input();
        pilot_controls();
        if (!score_settings_error.empty()) body_text(score_settings_error, error_color);
    } else {
        onboarding_name_required = onboarding_focus_name = false;
        body_text(tr("You can set up a pilot later in Leaderboards → Pilot.",
                     "パイロットはランキングの設定から後で連携できます。"), muted);
    }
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
        body_text(creating_pilot ? tr("Creating pilot…", "パイロットを作成中…") :
            pairing_code.empty() ? tr("Not linked", "未連携")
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
        if (pilot_profile.get("pilot", "device_owned", "") == "true")
            body_text(tr("Keep this profile. This pilot cannot be recovered by name if its device credential is lost.",
                         "このプロファイルを保管してください。端末の認証情報を失うと名前では復旧できません。"), muted);
        else if (button(tr("Manage pilot and devices", "パイロットと端末を管理"))) SDL_OpenURL("https://shmupdev.com/pilot");
    } else {
        if (page != Page::OnlineSetup && preferences.online_enabled("score_uploads"))
            body_text(tr("Link a pilot to upload your eligible runs. They wait here while you play offline.",
                         "パイロットを連携すると送信できます。オフライン中はこの端末に保存されます。"), muted);
        const auto draft = trim(pilot_name_draft);
        const auto attempted = pilot_profile.get(native_pilot_section, "attempted_name", "");
        const auto name = !attempted.empty() ? attempted : draft.empty() ? preferences.leaderboard_name() : draft;
        const bool existing_owner = !pilot_profile.get("pilot", "id", "").empty();
        if (!existing_owner) {
            ImGui::BeginDisabled(pilot_link.valid() || !valid_board_name(name));
            if (button(!attempted.empty() ? tr("Retry create pilot", "パイロット作成を再試行") :
                                             tr("Create pilot", "パイロットを作成"), true)) {
                opening_pilot = false;
                creating_pilot = true;
                score_settings_error.clear();
                pilot_link = std::async(std::launch::async, create_native_pilot, files.home, name);
            }
            ImGui::EndDisabled();
            ImGui::SameLine();
        }
        ImGui::BeginDisabled(pilot_link.valid() || !attempted.empty());
        if (button(opening_pilot ? tr("Connecting…", "接続中…") : tr("Link an existing pilot", "既存のパイロットを連携"))) {
            pilot_browser_name = valid_board_name(draft) ? draft : std::string();
            opening_pilot = true;
            creating_pilot = false;
            score_settings_error.clear();
            pilot_link = std::async(std::launch::async, begin_pilot_link, files.home);
        }
        ImGui::EndDisabled();
        if (!attempted.empty())
            body_text(std::string(tr("Retry with the same name: ", "同じ名前で再試行：")) + attempted, muted);
        else if (page == Page::OnlineSetup)
            body_text(tr("Create here without a browser. Linking an existing pilot uses browser approval.",
                         "新規作成はここでできます。既存のパイロットの連携にはブラウザーでの承認が必要です。"), muted);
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
        } catch (const std::exception& e) {
            score_settings_error = e.what();
            if (creating_pilot) pilot_profile = Preferences(files.home / "pilot.ini");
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
