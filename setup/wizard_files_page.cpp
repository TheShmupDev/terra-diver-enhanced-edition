#include "wizard.h"
#include "../src/oubu_setting.h"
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

void Wizard::download_progress() {
    using game_download::Phase;
    const auto phase = download_status.phase.load();
    const char *name = importing == Game::Saturn ? "Saturn" : importing == Game::Arcade ? "ST-V Arcade" : "Obu";
    const bool download = phase == Phase::Download;
    const bool install = phase == Phase::Import || phase == Phase::Idle;
    uint64_t done = download ? download_status.bytes.load() : progress.bytes.load();
    uint64_t total = download ? download_status.total.load() : progress.total_bytes.load();
    const bool count_files = install && importing != Game::Saturn;
    if (count_files) {
        done = progress.tracks.load();
        total = 3;
    }
    const bool stopping = progress.cancel.load();
    const bool connecting = download && !done;
    const char *action = stopping ? "Stopping " : connecting ? "Connecting · " : download ? "Downloading " :
                         phase == Phase::Verify ? "Verifying " : phase == Phase::Unpack ? "Unpacking " : "Installing ";
    body_text(std::string(action) + name);

    const bool measurable = total && !stopping && !connecting;
    done = std::min(done, total);
    if (measurable) {
        const auto percent = std::to_string(100 * done / total) + "%";
        ImGui::SameLine();
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x - ImGui::CalcTextSize(percent.c_str()).x);
        body_text(percent, accent);
    }
    const float fill = measurable ? float(done) / float(total) : -1.f - float(ImGui::GetTime());
    ImGui::ProgressBar(fill, {-1, 16}, "");

    std::string detail;
    if (quick_install) {
        const auto remaining = std::count_if(std::begin(install_order), std::end(install_order),
                                             [this](Game game) { return needs_download(game); });
        detail = "Item " + std::to_string(install_step) + " of " + std::to_string(install_step - 1 + remaining);
    }
    if (total && !stopping) {
        if (!detail.empty()) detail += " · ";
        if (count_files)
            detail += std::to_string(done) + " / " + std::to_string(total) + " files";
        else
            detail += std::to_string(done / (1024 * 1024)) + " / " + std::to_string(total / (1024 * 1024)) + " MiB";
    }
    if (download && download_status.attempt > 1)
        detail += (detail.empty() ? "" : " · ") + std::string("Backup ") + std::to_string(download_status.attempt - 1);
    if (!detail.empty()) body_text(detail, muted);
}

void Wizard::transfer_progress() {
    download_progress();
    ImGui::BeginDisabled(progress.cancel.load());
    if (button(quick_install ? "Pause download" : "Cancel")) {
        if (quick_install) pause_install();
        else progress.cancel = true;
    }
    ImGui::EndDisabled();
}

void Wizard::path_entry() {
    if (pad_mode) return;
    const float width = ImGui::CalcTextSize("Import").x + 2 * ImGui::GetStyle().FramePadding.x;
    ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - width - ImGui::GetStyle().ItemSpacing.x);
    const bool enter = ImGui::InputTextWithHint("##path", "Paste a file or folder path", files_path,
                                                sizeof files_path, ImGuiInputTextFlags_EnterReturnsTrue);
    ImGui::SameLine();
    auto path = trim(files_path);
    ImGui::BeginDisabled(path.empty());
    if (button("Import", false, {width, 0}) || (enter && !path.empty()))
        start_import(path);
    ImGui::EndDisabled();
}

void Wizard::download_leaderboard_setup() {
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
        const bool can_play = quick_install && has_arcade;
        if (can_play) {
            play_arcade_button();
            body_text("You can play while the download finishes.", muted);
        }
        transfer_progress();
        download_leaderboard_setup();
        return;
    }
    ImGui::BeginDisabled(dialog_open());
    const bool fresh = !has_saturn && !has_arcade;
    const auto state = preferences.get("setup", "downloads", "");
    const bool resume = (state == "paused" || state == "active") &&
                        (!has_saturn || !has_arcade || (include_ps1 && !has_oubu));
    body_text("Use your own game files", accent);
    if (!has_arcade) {
        body_text("Arcade (ST-V): choose sokyugrt.zip (game) and stvbios.zip (Japanese BIOS). "
                  "Keep both zipped; choose either first, or choose a folder containing both.", muted);
        if (terra_launcher::action("Import Arcade ROM and BIOS", true, 48)) browse(true, FileDialog::ArcadeZip);
    } else {
        body_text("Arcade (ST-V) installed", muted);
    }
    if (!has_saturn)
        body_text("Sega Saturn: choose the extracted Japanese Rev A disc folder with all its tracks.", muted);
    else
        body_text("Sega Saturn installed", muted);
    if (button(!has_saturn ? "Choose Saturn or ROM folder" : "Choose game folder",
               !has_saturn && has_arcade, {0, 32})) browse();
    if (has_arcade && button("Choose Arcade ROM or BIOS ZIP", false, {0, 32})) browse(true, FileDialog::ArcadeZip);
    if (!has_oubu) {
        if (button("Import optional PS1 disc for Obu", false, {0, 30})) browse(true, FileDialog::PlayStationDisc);
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip) || ImGui::IsItemFocused())
            ImGui::SetTooltip("Japanese SLPS-01172 disc in ISO, CUE or data BIN format.");
    } else {
        body_text("Optional PS1 ship installed", muted);
    }
    path_entry();

    ImGui::Spacing();
    if (!has_arcade || !has_saturn || resume) {
        if (button(resume ? "Resume automatic download" : "Auto-download game files", false, {0, 30}))
            begin_quick_install();
        if (!has_oubu && ImGui::Checkbox(terra_oubu::include_label, &include_ps1)) {
            if (!save_setup_choice("include_ps1", include_ps1 ? "true" : "false")) include_ps1 = !include_ps1;
        }
    }
    if (ImGui::CollapsingHeader("Individual downloads")) {
        auto file_row = [&](Game game, const char *label, bool installed) {
            if (installed) return;
            ImGui::PushID(static_cast<int>(game));
            if (button(label, false, {0, 30})) {
                importing = game;
                start_download();
            }
            ImGui::PopID();
        };
        file_row(Game::Arcade, "Download Arcade (ST-V)", has_arcade);
        file_row(Game::Saturn, "Download Sega Saturn", has_saturn);
        file_row(Game::PlayStation, "Download optional PS1 disc (232 MiB)", has_oubu);
        if (has_arcade && has_saturn && has_oubu) body_text("All game files are already installed.", muted);
    }
    if (!fresh) download_leaderboard_setup();
    ImGui::EndDisabled();
    if (has_saturn || has_arcade) {
        ImGui::Spacing();
        if (button("Open saves & logs", false, {0, 0}) && !SDL_OpenURL(folder_url(files.home).c_str()))
            error_message = "Your files are in " + files.home.u8string();
    }
}
} // namespace setup
