#include "wizard.h"
#include "wizard_widgets.h"
#include "../src/desktop/launcher_menu.h"
#include <algorithm>

namespace setup {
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

void Wizard::cancel_saturn_badge_check() {
    if (!saturn_badge_check.valid()) return;
    saturn_badge_progress.cancel = true;
    saturn_badge_checked = saturn_verified;
}

void Wizard::refresh_file_badges(Uint64 now) {
    using namespace std::chrono_literals;
    if (now >= files_badges_checked) {
        files_badges_checked = now + 250;
        const auto arcade_now = arcade::installed_stamp(files.home / "stv");
        if (arcade_now != arcade_badge_stamp) {
            arcade_badge_stamp = arcade_now;
            arcade_verified = arcade_now && arcade::verified(files.home / "stv") &&
                arcade::installed_stamp(files.home / "stv") == arcade_now;
        }
        const auto saturn_now = disc::installed_stamp(files.home / "disc");
        if (saturn_now != saturn_badge_stamp) {
            cancel_saturn_badge_check();
            saturn_badge_stamp = saturn_now;
            saturn_verified = saturn_badge_checked = false;
        }
        // The three extracted ship files are small and already content-checked.
        oubu_verified = ps_disc::installed(files.home / "ps1-oubu");
    }
    if (saturn_badge_check.valid() &&
        saturn_badge_check.wait_for(0ms) == std::future_status::ready) {
        const auto checked = saturn_badge_check.get();
        if (!saturn_badge_progress.cancel && saturn_badge_stamp == checked.stamp)
            saturn_verified = checked.verified && disc::installed_stamp(files.home / "disc") == checked.stamp;
    }
    if (saturn_badge_stamp && !saturn_badge_checked && !saturn_badge_check.valid()) {
        saturn_badge_checked = true;
        saturn_badge_progress.cancel = false;
        saturn_badge_progress.begin_bytes(0);
        try {
            saturn_badge_check = std::async(std::launch::async, [this, stamp = *saturn_badge_stamp] {
                try {
                    const auto path = files.home / "disc";
                    const bool valid = disc::verified(path, saturn_badge_progress) && disc::installed_stamp(path) == stamp;
                    return SaturnBadgeResult{stamp, valid};
                } catch (const std::exception&) {
                    return SaturnBadgeResult{stamp, false};
                }
            });
        } catch (const std::system_error&) {
            // A manual import still validates media if the background check cannot start.
        }
    }
}

void Wizard::files_page() {
    // A rejected picker selection must be visible even when the page scrolls.
    if (!error_message.empty()) body_text(error_message, error_color);
    if (!feedback.empty()) body_text(feedback, accent);
    if (import_job.valid()) {
        transfer_progress();
        return;
    }
    refresh_file_badges();
    ImGui::BeginDisabled(dialog_open());
    const bool fresh = !has_saturn && !has_arcade;
    if (fresh) {
        body_text(tr("Set up Sega Arcade (ST-V), Sega Saturn, or both. Either one is enough to play.",
                     "アーケード版（ST-V）とセガサターン版。どちらか一方でも、両方でも遊べます。"), accent);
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
    };
    auto saturn_info = [&] {
        ImGui::SeparatorText(tr("Sega Saturn", "セガサターン版"));
    };
    auto arcade_action = [&] {
        focus_route(Game::Arcade);
        const bool needs_bios = !arcade_verified && !arcade_files.bios_verified();
        const bool needs_game = !arcade_verified && !arcade_files.game_verified();
        if (terra_launcher::action(tr("Choose BIOS ZIP", "BIOSのZIPを選ぶ"), fresh && needs_bios, 42, !needs_bios))
            browse(true, FileDialog::ArcadeBiosZip);
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip | ImGuiHoveredFlags_NoNavOverride))
            ImGui::SetTooltip("%s", needs_bios ? tr("Choose the Japanese BIOS: stvbios.zip.", "日本版BIOSの stvbios.zip を選びます。")
                                              : tr("BIOS verified. Select to choose another ZIP.", "BIOSを確認済み。別のZIPも選べます。"));
        if (terra_launcher::action(tr("Choose Arcade Game ZIP", "アーケードゲームのZIPを選ぶ"),
                                   fresh && !needs_bios && needs_game, 42, !needs_game))
            browse(true, FileDialog::ArcadeGameZip);
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip | ImGuiHoveredFlags_NoNavOverride))
            ImGui::SetTooltip("%s", needs_game ? tr("Choose the game: sokyugrt.zip.", "ゲームの sokyugrt.zip を選びます。")
                                              : tr("Arcade game verified. Select to choose another ZIP.", "ゲームを確認済み。別のZIPも選べます。"));
        if (has_arcade && !arcade_verified)
            body_text(tr("Arcade files did not pass verification. Choose both ZIPs again.",
                         "アーケード版のデータを確認できません。ZIPを選び直してください。"), error_color);
        if (needs_bios != needs_game)
            body_text(needs_bios ? tr("Game selected. BIOS ZIP still needed.", "ゲームを選択済み。BIOSのZIPが必要です。")
                                : tr("BIOS selected. Arcade game ZIP still needed.", "BIOSを選択済み。ゲームのZIPが必要です。"), accent);
    };
    auto saturn_action = [&] {
        focus_route(Game::Saturn);
        if (terra_launcher::action(tr("Choose Saturn disc folder", "サターン版のディスクフォルダーを選ぶ"),
                                   fresh && !saturn_verified, 42, saturn_verified))
            browse(false, FileDialog::SaturnFolder);
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip | ImGuiHoveredFlags_NoNavOverride))
            ImGui::SetTooltip("%s", tr("Choose the Japanese Rev A disc folder. No Arcade files needed.",
                                       "日本版 Rev A のディスクフォルダーを選びます。アーケード版のデータは不要です。"));
        if (saturn_verified) body_text(tr("Ready to play.", "遊べます。"), accent);
        else if (saturn_badge_check.valid()) body_text(tr("Checking imported disc…", "ディスクを確認中…"), muted);
        else if (saturn_badge_stamp || has_saturn)
            body_text(tr("Disc files could not be verified. Choose the folder again.", "確認できません。フォルダーを選び直してください。"), error_color);
    };

    // Align the main routes; the scrollable page stacks them on narrow windows.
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

    ImGui::Dummy({0.f, 12.f});
    ImGui::SeparatorText(tr("Ōbu (optional)", "Ōbu（任意）"));
    if (terra_launcher::action(tr("Choose PlayStation disc", "PlayStation版のディスクを選ぶ"),
                               false, 36, oubu_verified, std::min(360.f, ImGui::GetContentRegionAvail().x)))
        browse(true, FileDialog::PlayStationDisc);
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip | ImGuiHoveredFlags_NoNavOverride))
        ImGui::SetTooltip("%s", tr("Unlock an extra ship using the Japanese PlayStation disc (SLPS-01172). Choose ISO, CUE or BIN.",
                                   "日本版PlayStationディスク（SLPS-01172）で機体を追加します。ISO、CUE、BINを選びます。"));
    ImGui::EndDisabled();
}
} // namespace setup
