#include "wizard.h"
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

void Wizard::obu_checkbox() {
    if (has_oubu) return;
    bool wanted = include_oubu;
    if (ImGui::Checkbox("Include Obu ship (PS1, 232 MiB)", &wanted) &&
        save_setup_choice("include_oubu", wanted ? "true" : "false"))
        include_oubu = wanted;
}

void Wizard::setup_page() {
    if (!feedback.empty()) body_text(feedback, muted);
    if (import_job.valid()) {
        download_progress();
        ImGui::Spacing();
        if (quick_install && importing != Game::PlayStation)
            obu_checkbox();
        if (quick_install && button("Pause download"))
            pause_install(false);
    } else {
        if (!has_saturn && !has_arcade) body_text("Download the Saturn and ST-V Arcade editions.");
        else if (!has_saturn) body_text("Download the Saturn edition.");
        else if (!has_arcade) body_text("Download the ST-V Arcade edition.");
        obu_checkbox();
        if (!has_saturn || !has_arcade || !has_oubu) {
            ImGui::BeginDisabled(has_saturn && has_arcade && !include_oubu);
            if (button("Start download", true, {-1, 48})) begin_quick_install();
            ImGui::EndDisabled();
        } else {
            body_text("All games installed.", mint);
        }
    }
    ImGui::Spacing();
    if (ImGui::TreeNode("Advanced")) {
        ImGui::BeginDisabled(import_job.valid() && !quick_install);
        if (button("Use local files"))
            pause_install(true);
        ImGui::EndDisabled();
        ImGui::TreePop();
    }
}

void Wizard::files_page() {
    if (import_job.valid()) {
        download_progress();
        if (!progress.cancel && button("Cancel")) progress.cancel = true;
        return;
    }
    if (!editing_files) {
        for (Game game : {Game::Saturn, Game::Arcade, Game::PlayStation}) {
            const char *name = game == Game::Saturn ? "Saturn" : game == Game::Arcade ? "ST-V Arcade" : "Obu (PS1)";
            if (button(name, false, {-1, 44})) edit_files(game);
        }
        if (!feedback.empty()) body_text(feedback, mint);
        return;
    }
    const bool arcade = importing == Game::Arcade;
    const bool ps = importing == Game::PlayStation;
    body_text(ps ? "Japanese PS1 disc (SLPS-01172) · ISO, CUE or data BIN"
                 : arcade ? "sokyugrt.zip + stvbios.zip"
                          : "Japanese Rev A disc folder (T-10616G V2.000)", muted);
    if (!feedback.empty()) body_text(feedback, mint);
    {
        ImGui::BeginDisabled(dialog_open());
        if (button(ps ? "Choose PS1 disc" : "Choose folder", ps))
            browse(ps);
        ImGui::SameLine();
        if (arcade) {
            if (button("Choose ZIP"))
                browse(true);
            ImGui::SameLine();
        }
        if (button("Paste path"))
            show_path = !show_path;
        if (!ps && button("Start download")) start_download();
        ImGui::EndDisabled();
        if (show_path) {
            ImGui::SetNextItemWidth(-1);
            bool submit = ImGui::InputTextWithHint("##path", "File or folder path", path_input,
                                                   sizeof path_input, ImGuiInputTextFlags_EnterReturnsTrue);
            const auto path = trim(path_input);
            ImGui::BeginDisabled(path.empty() || dialog_open());
            if (button("Add files", true) || submit)
                start_import(path);
            ImGui::EndDisabled();
        }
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
            auto key = preferences.get("keyboard", binding_key(i), keyboard_default(i));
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
    if (!ImGui::BeginTabBar("picture-sound", ImGuiTabBarFlags_DrawSelectedOverline))
        return;
    if (ImGui::BeginTabItem("General")) {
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
        ImGui::EndTabItem();
    }
    if (ImGui::BeginTabItem("More options")) {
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
        ImGui::EndTabItem();
    }
    ImGui::EndTabBar();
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

    auto shortcut = [&](int i) {
        auto key = preferences.get("keyboard", binding_key(i), keyboard_default(i));
        if (key == "Return") key = "Enter";
        if (!controllers.empty()) {
            auto [id, pad] = *controllers.begin();
            key += " / " + friendly_pad(pad, gamepad_binding(id, i));
        }
        return key;
    };
    auto hint = "Start: " + shortcut(0);
    if (has_arcade) hint += "     Arcade coin: " + shortcut(8);
    body_text(hint, muted);
    if (!feedback.empty()) body_text(feedback, mint);
    ImGui::Spacing();
    if (button("Replays")) {
        show_page(Page::Replays);
        refresh_replays();
    }
    ImGui::Spacing();
    if (!ImGui::TreeNode("Options")) return;
    const char *languages[] = {"Japanese", "English (basic)"};
    int language = preferences.get("game", "language", "japanese") == "english";
    field("Language");
    if (ImGui::Combo("##language", &language, languages, 2)) {
        preferences.set("game", "language", language ? "english" : "japanese");
        try {
            preferences.save();
        } catch (const std::exception &e) {
            error_message = e.what();
            preferences = Preferences(files.home / "settings.ini");
        }
    }
    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();
    if (button("Controls", false, {width, 44}))
        show_page(Page::Controls);
    ImGui::SameLine();
    if (button("Picture & sound", false, {-1, 44}))
        show_page(Page::Picture);
    if (button("Manage downloads", false, {width, 44}))
        show_page(Page::Setup);
    ImGui::SameLine();
    if (button("Open saves & logs", false, {-1, 44}) && !SDL_OpenURL(folder_url(files.home).c_str()))
        error_message = "Your files are in " + files.home.u8string();
    ImGui::TreePop();
}

} // namespace setup
