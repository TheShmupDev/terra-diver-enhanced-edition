#include "wizard.h"
#include "../src/stv/enhanced_options.h"
#include <algorithm>
#include "wizard_widgets.h"

namespace setup {
static std::string folder_url(const fs::path &path) {
    std::string out = "file://";
    auto raw = fs::absolute(path).generic_u8string();
    if (raw.front() != '/')
        out += '/';
    constexpr char hex[] = "0123456789ABCDEF";
    for (unsigned char c : raw) {
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
            std::string_view("/:-_.~").find(c) != std::string_view::npos)
            out += char(c);
        else {
            out += '%';
            out += hex[c >> 4];
            out += hex[c & 15];
        }
    }
    return out;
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
        body_text(percent, mint);
    }
    const float fill = measurable ? float(done) / float(total) : -1.f - float(ImGui::GetTime());
    ImGui::PushStyleColor(ImGuiCol_PlotHistogram, ImVec4(.32f, .76f, .61f, 1));
    ImGui::ProgressBar(fill, {-1, 16}, "");
    ImGui::PopStyleColor();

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
    const float width = ImGui::CalcTextSize("Import").x + 2 * ImGui::GetStyle().FramePadding.x;
    ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - width - ImGui::GetStyle().ItemSpacing.x);
    auto &path_input = page == Page::Experimental ? ship_path : files_path;
    const char *hint = page == Page::Experimental ? "Paste a PS1 disc path" : "Paste a file or folder path";
    const bool enter = ImGui::InputTextWithHint("##path", hint, path_input,
                                                sizeof path_input, ImGuiInputTextFlags_EnterReturnsTrue);
    ImGui::SameLine();
    auto path = trim(path_input);
    ImGui::BeginDisabled(path.empty());
    if (button("Import", false, {width, 0}) || (enter && !path.empty()))
        start_import(path, page == Page::Experimental ? std::optional(Game::PlayStation) : std::nullopt);
    ImGui::EndDisabled();
}

void Wizard::files_page() {
    if (!feedback.empty()) body_text(feedback, muted);
    if (import_job.valid()) {
        transfer_progress();
        return;
    }
    ImGui::BeginDisabled(dialog_open());
    if (!has_saturn && !has_arcade && button("Download both editions", true, {-1, 44}))
        begin_quick_install();
    for (Game game : install_order) {
        const bool arcade = game == Game::Arcade;
        const bool installed = arcade ? has_arcade : has_saturn;
        ImGui::PushID(static_cast<int>(game));
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(arcade ? "ST-V Arcade" : "Saturn");
        ImGui::SameLine(150);
        if (installed) {
            ImGui::AlignTextToFramePadding();
            body_text("Installed", mint);
        } else if (button("Download", false, {0, 0})) {
            importing = game;
            start_download();
        }
        ImGui::PopID();
    }

    ImGui::Spacing();
    body_text("Import local files");
    body_text("Drop a Saturn Rev A disc folder or the ST-V ZIPs (sokyugrt.zip and stvbios.zip).", muted);
    if (button("Choose folder", false, {0, 0})) browse();
    ImGui::SameLine();
    if (button("Choose ZIP", false, {0, 0})) browse(true, FileDialog::ArcadeZip);
    path_entry();
    ImGui::EndDisabled();
    if (has_saturn || has_arcade) {
        ImGui::Spacing();
        if (button("Open saves & logs", false, {0, 0}) && !SDL_OpenURL(folder_url(files.home).c_str()))
            error_message = "Your files are in " + files.home.u8string();
    }
}

void Wizard::controls_page() {
    if (!controllers.empty())
        body_text(SDL_GetGamepadName(controllers.begin()->second), mint);
    const auto rows = control_rows();
    const auto selected = std::find_if(rows.begin(), rows.end(), [&](const ControlRow &r) { return r.binding == binding_index; });
    const std::string hint = selected == rows.end() ? "All set." : std::string("Press a key or button for ") + selected->name + ".";
    body_text(feedback.empty() ? hint : feedback);
    if (ImGui::BeginTable("bindings", controllers.empty() ? 2 : 3, ImGuiTableFlags_SizingStretchSame)) {
        ImGui::TableSetupColumn("Action", ImGuiTableColumnFlags_WidthStretch, 1.35f);
        ImGui::TableSetupColumn("Keyboard");
        if (!controllers.empty())
            ImGui::TableSetupColumn("Controller");
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        body_text("Action", muted);
        ImGui::TableNextColumn();
        body_text("Keyboard", muted);
        if (!controllers.empty()) {
            ImGui::TableNextColumn();
            body_text("Controller", muted);
        }
        for (const auto &row : rows) {
            int i = row.binding;
            ImGui::PushID(i);
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::AlignTextToFramePadding();
            if (ImGui::Selectable(row.name)) select_control(i, binding_gamepad);
            if (binding_index == i) {
                ImGui::TableSetBgColor(ImGuiTableBgTarget_RowBg0, IM_COL32(35, 71, 64, 255));
                if (scroll_to_binding && !ImGui::IsItemVisible())
                    ImGui::SetScrollHereY();
                scroll_to_binding = false;
            }
            auto cell = [&](const std::string &value, bool pad) {
                ImGui::TableNextColumn();
                ImGui::PushID(pad ? "pad" : "key");
                const bool chosen = binding_index == i && binding_gamepad == pad;
                if (chosen) ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(.21f, .49f, .42f, 1));
                if (ImGui::Button((value + "###binding").c_str(), {-1, 0})) select_control(i, pad);
                if (chosen) ImGui::PopStyleColor();
                ImGui::PopID();
            };
            auto key = preferences.get("keyboard", binding_key(i == coin_binding ? saturn_x : i), keyboard_default(i));
            cell(key.empty() ? "Unassigned" : key == "Return" ? "Enter" : key, false);
            if (!controllers.empty()) {
                auto [id, pad] = *controllers.begin();
                auto name = gamepad_binding(id, i);
                cell(name.empty() ? "Unassigned" : friendly_pad(pad, name), true);
            }
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
}

// Keep values in a single column, including when the window is narrow.
static void field(const char *name) {
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(name);
    ImGui::SameLine(184);
    ImGui::SetNextItemWidth(-1);
}

void Wizard::picture_page() {
    field("Window");
    ImGui::Combo("##window", &window_mode, terra_window::names, IM_ARRAYSIZE(terra_window::names));
    const char *filters[] = {"Off", "Lottes", "Royale"};
    field("TV filter");
    ImGui::Combo("##filter", &crt, filters, 3);
    field("Volume");
    ImGui::SliderInt("##volume", &volume, 0, 100, "%d%%");
    ImGui::SetCursorPosX(184);
    if (button("Test sound"))
        test_audio();
    if (!feedback.empty())
        body_text(feedback, muted);
    ImGui::Spacing();
    const char *ranks[] = {"Off", "Number", "Graph", "Both"};
    const char *sync[] = {"Off", "On", "Adaptive"};
    field("Show difficulty");
    ImGui::Combo("##rank", &rank, ranks, 4);
    field("Screen sync");
    ImGui::Combo("##sync", &vsync, sync, 3);
#ifdef _WIN32
    const char *reflex_options[] = {"Off", "On", "Boost"};
    field("NVIDIA Reflex");
    ImGui::Combo("##reflex", &reflex, reflex_options, 3);
#endif
    field("Picture size");
    ImGui::Combo("##picture-size", &picture_scale, terra_picture::names, IM_ARRAYSIZE(terra_picture::names));
    if (has_saturn)
        ImGui::Checkbox("Reduce input lag (Saturn)", &reduce_saturn_input_lag);
    if (has_arcade)
        ImGui::Checkbox("Reduce sprite lag (Arcade)", &reduce_arcade_sprite_lag);
    if ((has_saturn && reduce_saturn_input_lag) || (has_arcade && reduce_arcade_sprite_lag))
        ImGui::Checkbox("Preview combat sprites", &preview_sprites);
}

void Wizard::ready_page() {
    const float width = (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) / 2;
    const float play_width = has_saturn && has_arcade ? width : -1;
    if (has_saturn && button("Play Saturn", true, {play_width, 52}))
        launch(Game::Saturn, false);
    if (has_saturn && has_arcade)
        ImGui::SameLine();
    if (has_arcade && button("Play ST-V Arcade", true, {play_width, 52}))
        launch(Game::Arcade, false);
    if (has_arcade) {
        bool quick = preferences.get("game", "arcade_quick_boot", "true") == "true";
        if (ImGui::Checkbox("Fast ST-V startup", &quick)) save_preference("game", "arcade_quick_boot", quick ? "true" : "false");
    }
    if (has_arcade && button("Play Enhanced Edition", true, {-1, 48}))
        launch(Game::Arcade, false, {}, false, true);
    if (has_arcade && ImGui::CollapsingHeader("Enhanced Edition settings")) {
        auto option = [&](const char* label, const char* key, bool initial) {
            bool value = preferences.get("game", key, initial ? "true" : "false") == "true";
            if (ImGui::Checkbox(label, &value)) save_preference("game", key, value ? "true" : "false");
        };
        for (const auto& item : enhanced::options) {
            if (item.section != enhanced::Section::Enhancements) continue;
            if (!has_saturn && std::string_view(item.key) == "enhanced_saturn_bullets") {
                body_text("Import the Saturn disc to select its bullet graphics.", muted);
                continue;
            }
            option(item.label, item.key, item.initial);
        }
        option("No slowdown", "enhanced_no_slowdown", false);
        if (has_oubu) option("Fourth ship (Obu)", "enhanced_oubu", true);
        else body_text("Install Obu on the Experimental tab to fly the fourth ship.", muted);

        ImGui::SeparatorText("Bug fixes");
        for (const auto& item : enhanced::options) {
            if (item.section == enhanced::Section::BugFixes) option(item.label, item.key, item.initial);
        }
    }

    ImGui::Spacing();
    const bool english = preferences.get("game", "language", "japanese") == "english";
    ImGui::TextUnformatted("Language (restart required)");
    if (ImGui::RadioButton("Japanese", !english) && english) save_preference("game", "language", "japanese");
    ImGui::SameLine();
    if (ImGui::RadioButton("English", english) && !english) save_preference("game", "language", "english");

    if (!feedback.empty()) body_text(feedback, mint);
}

void Wizard::save_preference(const char *section, const char *key, const char *value) {
    try {
        auto updated = preferences;
        updated.set(section, key, value);
        if (std::string_view(key) == "replay_uploads" && std::string_view(value) == "false")
            updated.set("online", "score_uploads", "false");
        updated.save();
        preferences = std::move(updated);
        error_message.clear();
    } catch (const std::exception &e) {
        error_message = e.what();
    }
}

void Wizard::experimental_page() {
    body_text("Online leaderboards");
    auto online_toggle = [&](const char *label, const char *key) {
        bool enabled = preferences.online_enabled(key);
        if (ImGui::Checkbox(label, &enabled)) {
            save_preference("online", key, enabled ? "true" : "false");
            submit_score = false;
        }
    };
    online_toggle("Show in game", "leaderboards");
    ImGui::SameLine(200);
    if (button("View leaderboard", false, {0, 0}) && !SDL_OpenURL((std::string(replay_server) + "/leaderboard").c_str()))
        error_message = "Could not open the browser.";
    online_toggle("Allow replay uploads", "replay_uploads");
    ImGui::SameLine(200);
    ImGui::BeginDisabled(!preferences.online_enabled("replay_uploads"));
    online_toggle("Allow score uploads", "score_uploads");
    ImGui::EndDisabled();
    ImGui::Spacing();
    body_text("Fourth ship · Obu");
    if (!feedback.empty()) body_text(feedback, muted);
    if (import_job.valid()) {
        transfer_progress();
        return;
    }
    if (!has_oubu) {
        body_text("Download the ship or import a Japanese PS1 disc (SLPS-01172).", muted);
        ImGui::BeginDisabled(dialog_open());
        if (button("Download Obu (232 MiB)", true)) {
            importing = Game::PlayStation;
            start_download();
        }
        ImGui::SameLine();
        if (button("Choose PS1 disc")) browse(true, FileDialog::PlayStationDisc);
        path_entry();
        ImGui::EndDisabled();
        return;
    }
    if (!has_saturn && !has_arcade) body_text("Installed. Add an edition on the Files tab to play.", mint);
    auto ship_toggle = [&](const char *label, const char *key) {
        bool enabled = preferences.get("game", key, "false") == "true";
        if (ImGui::Checkbox(label, &enabled)) save_preference("game", key, enabled ? "true" : "false");
    };
    if (has_saturn) ship_toggle("Enable in Saturn", "saturn_oubu");
    if (has_arcade) ship_toggle("Enable in ST-V Arcade", "arcade_oubu");
}

} // namespace setup
