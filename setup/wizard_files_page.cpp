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
    const bool checking = importing == Game::Arcade && !progress.tracks.load();
    body_text(std::string(stopping ? tr("Stopping ", "中止しています：") :
                         checking ? tr("Checking ", "確認中：") : tr("Importing ", "取り込み中：")) + name);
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
    if (!ImGui::CollapsingHeader(tr("Optional: Join the leaderboard", "任意：ランキングに参加"))) return;
    if (offer) {
        body_text(tr("Share eligible scores and replays publicly under your pilot name.", "名前、スコア、リプレイが公開されます。"), muted);
        if (button(tr("Share scores and replays", "スコアとリプレイを公開する"))) {
            const auto name = preferences.leaderboard_name();
            save_score_choice(true, name.empty() ? suggest_pilot() : name);
        }
        ImGui::SameLine();
        if (button(tr("Skip for now", "今はしない"))) {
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
    if (fresh) {
        body_text(tr("Choose Arcade (ST-V) or Sega Saturn. You only need files for one.",
                     "アーケード版（ST-V）かセガサターン版を選んでください。どちらか一方で遊べます。"), accent);
        ImGui::Spacing();
    }
    auto focus_route = [&](Game edition) {
        if (focus_file_edition && *focus_file_edition == edition) {
            ImGui::SetKeyboardFocusHere();
            ImGui::SetNavCursorVisible(true);
            focus_file_edition.reset();
        }
    };

    auto arcade_info = [&] {
        ImGui::SeparatorText(tr("Arcade (ST-V)", "アーケード版（ST-V）"));
        if (has_arcade) body_text(tr("Ready to play.", "遊べます。"), accent);
        else body_text(tr("Keep stvbios.zip (Japanese BIOS) and sokyugrt.zip (game) zipped. "
                          "If they're together, choose either one to find the other.",
                          "stvbios.zip（日本版BIOS）と sokyugrt.zip（ゲーム）は解凍しません。"
                          "同じフォルダーなら片方を選ぶだけで読み込めます。"), muted);
    };
    auto saturn_info = [&] {
        ImGui::SeparatorText(tr("Sega Saturn", "セガサターン版"));
        if (has_saturn) body_text(tr("Ready to play.", "遊べます。"), accent);
        else body_text(tr("Use the Japanese Rev A disc folder with all its tracks. No Arcade ROM or BIOS needed.",
                          "日本版 Rev A の全トラックが入ったフォルダーを使います。"
                          "アーケード版のROMやBIOSは不要です。"), muted);
    };
    auto arcade_action = [&] {
        focus_route(Game::Arcade);
        const bool needs_bios = arcade_files.bios.empty();
        const bool needs_game = arcade_files.game.empty();
        if (terra_launcher::action(tr("Choose BIOS ZIP", "BIOSのZIPを選ぶ"), fresh && needs_bios, 42))
            browse(true, FileDialog::ArcadeBiosZip);
        if (terra_launcher::action(tr("Choose Arcade Game ZIP", "アーケードゲームのZIPを選ぶ"),
                                   fresh && !needs_bios && needs_game, 42))
            browse(true, FileDialog::ArcadeGameZip);
        if (needs_bios != needs_game)
            body_text(needs_bios ? tr("Game selected. BIOS ZIP still needed.", "ゲームを選択済み。BIOSのZIPが必要です。")
                                : tr("BIOS selected. Arcade game ZIP still needed.", "BIOSを選択済み。ゲームのZIPが必要です。"), accent);
    };
    auto saturn_action = [&] {
        focus_route(Game::Saturn);
        if (terra_launcher::action(tr("Choose Saturn disc folder", "サターン版のディスクフォルダーを選ぶ"), fresh, 42))
            browse(false, FileDialog::SaturnFolder);
    };

    // Keep descriptions and primary buttons aligned, even when one wraps;
    // the existing scrollable page receives stacked options on narrow windows.
    if (ImGui::GetContentRegionAvail().x >= 700.f &&
        ImGui::BeginTable("##install-editions", 2, ImGuiTableFlags_SizingStretchSame | ImGuiTableFlags_BordersInnerV)) {
        ImGui::TableNextColumn();
        arcade_info();
        ImGui::TableNextColumn();
        saturn_info();
        ImGui::TableNextColumn();
        arcade_action();
        ImGui::TableNextColumn();
        saturn_action();
        ImGui::EndTable();
    } else {
        arcade_info();
        arcade_action();
        ImGui::Spacing();
        saturn_info();
        saturn_action();
    }

    ImGui::Spacing();
    const auto optional = tr("Optional: Unlock Ōbu", "任意：追加機体 Ōbu");
    if (fresh) ImGui::SeparatorText(optional);
    const bool show_extra = fresh || ImGui::CollapsingHeader(has_oubu ? tr("Optional: Ōbu is unlocked", "任意：追加機体 Ōbu は登録済み") : optional);
    if (show_extra && !has_oubu) {
        body_text(tr("Use a Japanese PlayStation disc dump (SLPS-01172). Not required to play.",
                     "日本版PlayStationディスク（SLPS-01172）のデータを使います。なくても遊べます。"), muted);
        if (button(tr("Choose PlayStation disc", "PlayStation版のディスクを選ぶ"), false, {0, 34}))
            browse(true, FileDialog::PlayStationDisc);
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip) || ImGui::IsItemFocused())
            ImGui::SetTooltip("%s", tr("Choose an ISO, CUE or data BIN file.", "ISO、CUE、データトラックのBINを選んでください。"));
    } else if (show_extra) {
        body_text(tr("Ōbu is unlocked.", "追加機体 Ōbu を取り込み済み。"), accent);
    }
    if (fresh) path_entry();
    else if (ImGui::CollapsingHeader(tr("More file options", "その他のファイル操作"))) {
        path_entry();
        if (button(tr("Open saves & logs", "セーブとログを開く"), false, {0, 0}) && !SDL_OpenURL(folder_url(files.home).c_str()))
            error_message = tr("Your files are in ", "ファイルの場所：") + files.home.u8string();
    }
    if (!fresh) files_leaderboard_setup();
    ImGui::EndDisabled();
}
} // namespace setup
