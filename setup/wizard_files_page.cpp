#include "wizard.h"
#include "wizard_widgets.h"
#include "../src/desktop/launcher_menu.h"
#include <algorithm>

namespace setup {
static std::string folder_url(const fs::path &path) {
    std::string url = "file://";
    const auto path_bytes = fs::absolute(path).generic_u8string();
    if (path_bytes.front() != '/')
        url += '/';
    constexpr char hex[] = "0123456789ABCDEF";
    for (unsigned char c : path_bytes) {
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
            std::string_view("/:-_.~").find(c) != std::string_view::npos)
            url += char(c);
        else {
            url += '%';
            url += hex[c >> 4];
            url += hex[c & 15];
        }
    }
    return url;
}

void Wizard::transfer_progress() {
    const char *name = importing == Game::Saturn ? "Sega Saturn" : importing == Game::Arcade ? "ST-V Arcade" : "Ōbu";
    const bool stopping = progress.cancel.load();
    body_text(std::string(stopping ? tr("Stopping ", "中止しています：") : tr("Importing ", "取り込み中：")) + name);
    const bool count_files = importing != Game::Saturn;
    const auto total = count_files ? uint64_t(3) : progress.total_bytes.load();
    const auto done = std::min(total, count_files ? uint64_t(progress.tracks.load()) : progress.bytes.load());
    const float fill = total && !stopping ? float(done) / float(total) : -1.f - float(ImGui::GetTime());
    ImGui::ProgressBar(fill, {-1, 16}, "");
    ImGui::BeginDisabled(stopping);
    if (button(tr("Cancel", "キャンセル"))) progress.cancel = true;
    ImGui::EndDisabled();
}

void Wizard::path_entry() {
    if (pad_mode) return;
    const float width = ImGui::CalcTextSize(tr("Import", "取り込む")).x + 2 * ImGui::GetStyle().FramePadding.x;
    ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - width - ImGui::GetStyle().ItemSpacing.x);
    const bool enter = ImGui::InputTextWithHint("##path", tr("Paste a file or folder path", "ファイルやフォルダーのパスを貼り付け"), files_path,
                                                sizeof files_path, ImGuiInputTextFlags_EnterReturnsTrue);
    ImGui::SameLine();
    auto path = trim(files_path);
    ImGui::BeginDisabled(path.empty());
    if (button(tr("Import", "取り込む"), false, {width, 0}) || (enter && !path.empty()))
        start_import(path);
    ImGui::EndDisabled();
}

void Wizard::files_leaderboard_setup() {
    const auto choice = preferences.get("online", "leaderboard_onboarding", "");
    const bool offer = choice == "offer";
    const bool needs_link = choice == "joined" &&
                            !preferences.score_queue().empty() &&
                            pilot_profile.get("pilot", "device", "").empty();
    if (!offer && !needs_link) return;

    ImGui::Spacing();
    body_text("Join the leaderboard", accent);
    if (offer) {
        body_text("Share eligible scores and their replays publicly under your pilot name. This is optional.", muted);
        if (button("Opt in to score and replay sharing")) {
            const auto name = preferences.leaderboard_name();
            save_score_choice(true, name.empty() ? suggest_pilot() : name);
        }
        ImGui::SameLine();
        if (button("Skip for now")) {
            save_preference("online", "leaderboard_onboarding", "skipped");
        }
    } else {
        pilot_controls();
    }
    if (!score_settings_error.empty()) body_text(score_settings_error, error_color);
    if (!error_message.empty()) body_text(error_message, error_color);
}

void Wizard::files_page() {
    if (!feedback.empty()) body_text(feedback, muted);
    if (import_job.valid()) {
        transfer_progress();
        files_leaderboard_setup();
        return;
    }
    ImGui::BeginDisabled(dialog_open());
    const bool fresh = !has_saturn && !has_arcade;
    body_text(tr("Use your own game files", "お持ちのゲームデータを使う"), accent);
    if (!has_arcade) {
        body_text(tr("Arcade (ST-V): choose sokyugrt.zip (game) and stvbios.zip (Japanese BIOS). "
                     "Keep both zipped; choose either first, or choose a folder containing both.",
                     "アーケード版（ST-V）：sokyugrt.zip（ゲーム）と stvbios.zip（日本版BIOS）が必要です。"
                     "ZIPは解凍せず、どちらか一つずつ選ぶか、両方が入ったフォルダーを選んでください。"), muted);
        if (terra_launcher::action(tr("Import Arcade ROM and BIOS", "アーケード版のROMとBIOSを取り込む"), true, 48)) browse(true, FileDialog::ArcadeZip);
    } else {
        body_text(tr("Arcade (ST-V) installed", "アーケード版（ST-V）を取り込み済み"), muted);
    }
    if (!has_saturn)
        body_text(tr("Sega Saturn: choose the extracted Japanese Rev A disc folder with all its tracks.", "セガサターン版：日本版 Rev A の全トラックが入ったフォルダーを選んでください。"), muted);
    else
        body_text(tr("Sega Saturn installed", "セガサターン版を取り込み済み"), muted);
    if (button(!has_saturn ? tr("Choose Saturn or ROM folder", "サターン版またはROMのフォルダーを選ぶ") : tr("Choose game folder", "ゲームのフォルダーを選ぶ"),
               !has_saturn && has_arcade, {0, 32})) browse();
    if (has_arcade && button(tr("Choose Arcade ROM or BIOS ZIP", "アーケード版のROMまたはBIOSのZIPを選ぶ"), false, {0, 32})) browse(true, FileDialog::ArcadeZip);
    if (!has_oubu) {
        if (button(tr("Import optional PS1 disc for Obu", "Ōbu用のPS1ディスクを取り込む（任意）"), false, {0, 30})) browse(true, FileDialog::PlayStationDisc);
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip) || ImGui::IsItemFocused())
            ImGui::SetTooltip("%s", tr("Japanese SLPS-01172 disc in ISO, CUE or data BIN format.",
                                      "日本版 SLPS-01172 の ISO、CUE、またはデータトラックのBINを選んでください。"));
    } else {
        body_text(tr("Optional PS1 ship installed", "PS1版の追加機体を取り込み済み"), muted);
    }
    path_entry();

    if (!fresh) files_leaderboard_setup();
    ImGui::EndDisabled();
    if (has_saturn || has_arcade) {
        ImGui::Spacing();
        if (button(tr("Open saves & logs", "セーブとログを開く"), false, {0, 0}) && !SDL_OpenURL(folder_url(files.home).c_str()))
            error_message = tr("Your files are in ", "ファイルの場所：") + files.home.u8string();
    }
}
} // namespace setup
