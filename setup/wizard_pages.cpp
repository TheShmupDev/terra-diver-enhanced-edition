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

void Wizard::files_page() {
    if (!editing_files) {
        body_text("Drop your files here or choose a game.", muted);
        for (Game game : {Game::Saturn, Game::Arcade}) {
            bool present = game == Game::Saturn ? has_saturn : has_arcade;
            const char *name = game == Game::Saturn ? "Sega Saturn" : "ST-V Arcade";
            std::string action = name;
            if (has_saturn || has_arcade)
                action = std::string(present ? "Replace " : "Add ") + name + " files";
            if (button(action.c_str(), !present, {-1, 48}))
                edit_files(game);
        }
        if (has_saturn || has_arcade) {
            ImGui::Spacing();
            if (button("Open saves & logs") && !SDL_OpenURL(folder_url(files.home).c_str()))
                error_message = "Your files are in " + files.home.u8string();
        }
        return;
    }
    const bool arcade = importing == Game::Arcade;
    body_text(arcade ? "Drop sokyugrt.zip and stvbios.zip here, or choose their folder."
                     : "Drop or choose your Saturn BIN folder.", muted);
    if (!arcade)
        body_text("Japanese Rev A disc (T-10616G V2.000)", muted);
    if (!feedback.empty())
        body_text(feedback, mint);
    if (import_job.valid()) {
        int n = progress.tracks.load();
        int total = arcade ? 3 : 52;
        auto msg = "Checking " + std::to_string(n) + " / " + std::to_string(total);
        ImGui::ProgressBar(float(n) / total, ImVec2(-1, 24), msg.c_str());
        if (button("Cancel import"))
            progress.cancel = true;
    } else {
        ImGui::BeginDisabled(dialog_open());
        if (button("Choose folder", true))
            browse();
        ImGui::SameLine();
        if (arcade) {
            if (button("Choose ZIP"))
                browse(true);
            ImGui::SameLine();
        }
        if (button("Paste path"))
            show_path = !show_path;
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
            auto key = preferences.get("keyboard", binding_keys[i], keyboard_defaults[i]);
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
        auto key = preferences.get("keyboard", binding_keys[i], keyboard_defaults[i]);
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

    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();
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
    if (ImGui::Checkbox(terra_oubu::checkbox_label, &use_oubu) &&
        !terra_oubu::remember(files.home, false))
        error_message = "Could not save the ship choice.";
    if (use_oubu)
        body_text(terra_oubu::pilot_hint, muted);

    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();
    if (button("Controls", false, {width, 44}))
        show_page(Page::Controls);
    ImGui::SameLine();
    if (button("Picture & sound", false, {-1, 44}))
        show_page(Page::Picture);
    if (button("Replays", false, {width, 44})) {
        show_page(Page::Replays);
        refresh_replays();
    }
    ImGui::SameLine();
    if (button("Game files", false, {-1, 44})) {
        editing_files = false;
        show_page(Page::Disc);
    }
}

} // namespace setup
