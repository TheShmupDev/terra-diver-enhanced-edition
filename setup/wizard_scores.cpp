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
    return !pilot_device_unavailable && has_local_pilot_link(files.home, pilot_profile.get("pilot", "id", ""),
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
    if (game_process || pilot_link.valid() || !valid_new_pilot_name(name)) return;
    creating_pilot = true;
    creating_pilot_share = pilot_share_draft;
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
    ImGui::BeginDisabled(pilot_rename.valid());
    if (ImGui::Checkbox(tr("Share scores and replays", "スコアとリプレイを公開する"), &enabled))
        save_score_choice(enabled, preferences.leaderboard_name());
    ImGui::EndDisabled();
    const char* help = tr("Publishes future eligible scores and replays under your pilot name.",
                          "今後の対象スコアとリプレイがパイロット名で公開されます。");
    if (compact) item_tooltip(help);
    else body_text(help, muted);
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
    if (pilot_linked() || !pilot_profile.get("pilot", "id", "").empty()) return;
    const auto attempted = pilot_profile.get(native_pilot_section, "attempted_name", "");
    const bool matching_retry = !attempted.empty() && attempted == trim(pilot_name_draft);
    ImGui::BeginDisabled(creating_pilot || matching_retry);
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
}

void Wizard::pilot_status() {
    if (pilot_linked()) {
        body_text(std::string(tr("Pilot: ", "パイロット：")) + preferences.leaderboard_name(), accent);
        return;
    }
    if (!pilot_profile.get("pilot", "id", "").empty())
        body_text(tr("This pilot cannot be verified on this device. Sharing is off.",
                     "この端末でパイロットを確認できません。公開はオフです。"), muted);
    else body_text(tr("No pilot set up", "パイロット未設定"), muted);
    if (local_pilot_runs && *local_pilot_runs && !preferences.score_queue().empty())
        body_text(std::to_string(*local_pilot_runs) +
                  tr(*local_pilot_runs == 1 ? " eligible run saved on this device." : " eligible runs saved on this device.",
                     "件の対象リプレイがこの端末に保存されています。"), muted);
}

void Wizard::pilot_controls() {
    if (pilot_linked()) {
        pilot_rename_controls();
        return;
    }
    if (!pilot_profile.get("pilot", "id", "").empty()) return;
    ImGui::BeginDisabled(creating_pilot || game_process);
    ImGui::Checkbox(tr("Share scores and replays", "スコアとリプレイを公開する"), &pilot_share_draft);
    ImGui::EndDisabled();
    body_text(tr("If selected, future eligible scores and replays will be public under your pilot name.",
                 "オンにすると、今後の対象スコアとリプレイがパイロット名で公開されます。"), muted);
    const auto draft = trim(pilot_name_draft);
    const auto attempted = pilot_profile.get(native_pilot_section, "attempted_name", "");
    const auto* create = tr("Create pilot", "パイロットを作成");
    const auto* retry = tr("Retry creating pilot", "作成を再試行");
    const auto* working = tr("Creating pilot…", "パイロットを作成中…");
    const auto* label = creating_pilot ? working :
        (!attempted.empty() || pilot_create_failed) && rejected_pilot_name.empty() ? retry : create;
    const auto width = std::max({ImGui::CalcTextSize(create).x, ImGui::CalcTextSize(retry).x,
        ImGui::CalcTextSize(working).x}) + 2.f * ImGui::GetStyle().FramePadding.x;
    ImGui::BeginDisabled(game_process || pilot_link.valid() || !valid_new_pilot_name(draft) ||
        (!attempted.empty() && attempted != draft) || draft == rejected_pilot_name);
    if (button(label, true, {width, 40})) begin_native_pilot(draft);
    ImGui::EndDisabled();
}

void Wizard::pilot_rename_controls() {
    const auto current_name = preferences.leaderboard_name();
    if (!show_pilot_rename) {
        if (button(tr("Change pilot name", "パイロット名を変更"))) {
            SDL_strlcpy(new_pilot_name, current_name.c_str(), sizeof new_pilot_name);
            show_pilot_rename = true;
            pilot_rename_feedback.clear();
            pilot_rename_error.clear();
        }
    } else {
        body_text(tr("New pilot name", "新しいパイロット名"));
        ImGui::BeginDisabled(pilot_rename.valid());
        ImGui::SetNextItemWidth(std::min(330.f, ImGui::GetContentRegionAvail().x));
        if (ImGui::InputText("##new-pilot-name", new_pilot_name, sizeof new_pilot_name))
            pilot_rename_error.clear();
        ImGui::EndDisabled();
        body_text(tr("Your scores, replays and sharing settings stay with this pilot.",
                     "スコア、リプレイ、公開設定はそのままです。"), muted);
        const auto draft = trim(new_pilot_name);
        if (!draft.empty() && !valid_new_pilot_name(draft))
            body_text(tr("Choose up to 20 letters, numbers, spaces, dots, underscores or hyphens.",
                         "英数字、空白、ピリオド、下線、ハイフンを20文字まで使えます。"), error_color);
        ImGui::BeginDisabled(pilot_rename.valid() || pilot_link.valid() || score_upload.valid() ||
                             replay_transfer.valid() || game_process || !valid_new_pilot_name(draft) || draft == current_name);
        if (button(pilot_rename.valid() ? tr("Changing name…", "名前を変更中…") : tr("Save new name", "新しい名前を保存"), true)) {
            pilot_rename_feedback.clear();
            pilot_rename_error.clear();
            pilot_rename = std::async(std::launch::async, rename_native_pilot, files.home,
                pilot_profile.get("pilot", "id", ""), pilot_profile.get("pilot", "device", ""), draft);
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        ImGui::BeginDisabled(pilot_rename.valid());
        if (button(tr("Cancel", "キャンセル"))) {
            show_pilot_rename = false;
            pilot_rename_error.clear();
        }
        ImGui::EndDisabled();
    }
    if (!pilot_rename_feedback.empty()) body_text(pilot_rename_feedback, accent);
    if (!pilot_rename_error.empty()) body_text(pilot_rename_error, error_color);
}

void Wizard::poll_pilot_rename() {
    using namespace std::chrono_literals;
    if (!pilot_rename.valid() || game_process || pilot_rename.wait_for(0ms) != std::future_status::ready) return;
    next_pilot_check = SDL_GetTicks() + 60000;
    try {
        const auto link = pilot_rename.get();
        const Preferences profile(files.home / "pilot.ini");
        if (profile.get("pilot", "id", "") != link.id || profile.get("pilot", "device", "") != link.code ||
            !has_local_pilot_link(files.home, link.id, link.code)) {
            pilot_rename_error = tr("This pilot changed during the request. No local changes made.",
                                    "処理中にパイロットが変わりました。この端末の設定は変更していません。");
            return;
        }
        // Update only the label. Reuse the ID, credential and existing queue,
        // and read sharing from disk rather than reinstating stale choices.
        auto next = Preferences(files.home / "settings.ini");
        next.set("online", "board_name", link.name);
        next.set("replays", "pilot", link.name);
        next.save();
        preferences = std::move(next);
        show_pilot_rename = false;
        pilot_rename_feedback = tr("Pilot name changed.", "パイロット名を変更しました。");
        pilot_rename_error.clear();
        online_board.reset();
    } catch (const PilotRenameError& e) {
        if (!launcher_japanese) pilot_rename_error = e.what();
        else switch (e.issue) {
        case PilotRenameIssue::NameTaken: pilot_rename_error = "この名前は使われています。別の名前を入力してください。"; break;
        case PilotRenameIssue::Connection: pilot_rename_error = "変更を確認できません。通信を確認し、同じ名前で再試行してください。"; break;
        case PilotRenameIssue::Unavailable: pilot_rename_error = "現在は名前を変更できません。"; break;
        case PilotRenameIssue::NotAuthorized: pilot_rename_error = "この端末でパイロットを確認できません。"; break;
        case PilotRenameIssue::Invalid: pilot_rename_error = "有効な名前を入力してください。"; break;
        case PilotRenameIssue::Unconfirmed: pilot_rename_error = "変更を確認できません。同じ名前で再試行してください。"; break;
        }
    } catch (const std::exception&) {
        pilot_rename_error = tr("Could not save the confirmed name. Retry the same name.",
                                "確認した名前を保存できません。同じ名前で再試行してください。");
    }
}

void Wizard::poll_pilot() {
    using namespace std::chrono_literals;
    const auto now = SDL_GetTicks();
    if (pilot_link.valid()) {
        // A result can arrive while playing. Don't change effective settings
        // or record a new grant until that game closes.
        if ((creating_pilot && game_process) || pilot_link.wait_for(0ms) != std::future_status::ready) return;
        try {
            const auto link = pilot_link.get();
            if (creating_pilot) {
                auto profile = Preferences(files.home / "pilot.ini");
                const auto owner = profile.get("pilot", "id", "");
                if (!owner.empty() && owner != link.id)
                    throw std::runtime_error("This profile already belongs to another pilot.");
                if (link.id.empty() || !has_local_pilot_link(files.home, link.id, link.code))
                    throw std::runtime_error("The new pilot could not be verified. Retry the same name.");
                if (owner.empty()) {
                    // A new identity never adopts earlier unlinked uploads. Retain
                    // old runs on disk but only bind a fresh queue on explicit consent.
                    auto next = Preferences(files.home / "settings.ini");
                    next.set("online", "automatic_scores", "off");
                    next.set("online", "score_uploads", "false");
                    next.set("online", "replay_uploads", "false");
                    next.set("online", "board_name", link.name);
                    next.set("replays", "pilot", link.name);
                    next.save();
                    preferences = std::move(next);
                    submit_score = false;

                    profile.set("pilot", "id", link.id);
                    profile.set("pilot", "device", link.code);
                    profile.set("pilot", "device_owned", "true");
                    profile.set(native_pilot_section, "code", "");
                    profile.set(native_pilot_section, "attempted_name", "");
                    profile.save();
                    pilot_profile = std::move(profile);
                    next_score_check = retry_upload_at = 0;
                    score_settings_error.clear();
                    if (creating_pilot_share) save_score_choice(true, link.name);
                } else {
                    // Another copy finished the same verified enrollment. Its
                    // saved upload choice supersedes this old draft.
                    pilot_profile = std::move(profile);
                    preferences = Preferences(files.home / "settings.ini");
                    submit_score = preferences.online_enabled("score_uploads");
                    score_settings_error.clear();
                }
                pilot_share_draft = false;
            } else {
                // Refresh only an already stored device/owner pair. A revoked
                // or mismatched response suspends sharing but never rewrites
                // or deletes the existing credential, name or queue.
                const auto owner = pilot_profile.get("pilot", "id", "");
                if (link.expired || link.id.empty() || link.id != owner ||
                    link.code != pilot_profile.get("pilot", "device", "")) {
                    pilot_device_unavailable = true;
                } else {
                    pilot_device_unavailable = false;
                    if (preferences.leaderboard_name() != link.name) {
                        auto next = preferences;
                        next.set("online", "board_name", link.name);
                        next.set("replays", "pilot", link.name);
                        next.save();
                        preferences = std::move(next);
                    }
                    score_settings_error.clear();
                }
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
        creating_pilot = false;
        creating_pilot_share = false;
        next_pilot_check = now + 60000;
    }
    if (now < next_pilot_check) return;
    next_pilot_check = now + 3000;
    if (!pilot_rename.valid() && pilot_linked() && preferences.online_enabled("score_uploads"))
        pilot_link = std::async(std::launch::async, check_pilot_link, files.home,
            pilot_profile.get("pilot", "device", ""));
}

void Wizard::poll_scores() {
    using namespace std::chrono_literals;
    poll_pilot_rename();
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
                            pilot_linked() && !pilot_link.valid() && !pilot_rename.valid();
    fs::path upload;
    std::error_code error;
    for (fs::directory_iterator it(queue, error), end; !error && it != end; it.increment(error)) {
        auto file = it->path() / "run.tdr";
        if (!fs::is_regular_file(file, error)) { error.clear(); continue; }
        ++found;
        const auto points = terra_replay::reported_score(file);
        const auto name = it->path().filename().string();
        const auto suffix = name.size() >= 5 ? name.substr(name.size() - 5) : "";
        if (points && (suffix == "-exit" || suffix == "-live")) {
            if (score_rank.valid()) continue;
            // Claim once for either destination. Never submit the renamed file
            // while its verified-board snapshot is in flight, even on a later scan.
            const auto claimed = queue / (name + "-shown");
            fs::rename(file.parent_path(), claimed, error);
            if (error) { error.clear(); continue; }
            file = claimed / file.filename();
            score_rank = std::async(std::launch::async, queued_rank_notice, points, terra_replay::reported_ship(file),
                                    preferences.leaderboard_name(), file, terra_replay::reported_difficulty(file));
            continue;
        }
        if (can_upload && !score_rank.valid() && upload.empty()) upload = file;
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
        if (launcher_japanese) score_notice::localize_scoring_label(score_toast);
        toast_until = now + 1000 * score_notice::display_seconds(message.icon);
        return true;
    };
    if (now >= toast_until && !score_notices.empty() && display(score_notices.front()))
        score_notices.pop_front();
}
}
