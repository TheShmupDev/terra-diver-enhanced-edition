#include "wizard.h"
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
    title("Your games");
    body_text("Add the versions you want to play. You can add more later.", muted);
    ImGui::BeginDisabled(import_job.valid() || dialog_open());
    if (ImGui::BeginTable("games", 3, ImGuiTableFlags_SizingStretchProp)) {
        for (int row = 0; row < (ps_supported ? 3 : 2); ++row) {
            Game game = row == 2 ? Game::PlayStation : row == 1 ? Game::Arcade : Game::Saturn;
            bool ps = game == Game::PlayStation, present = ps ? has_ps : row == 1 ? has_arcade : has_saturn;
            ImGui::PushID(row);
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted(ps ? "PlayStation" : row == 1 ? "ST-V Arcade" : "Saturn");
            ImGui::TableNextColumn();
            ImGui::AlignTextToFramePadding();
            if (ps && present)
                ImGui::Checkbox("Show in Play", &ps_enabled);
            else
                body_text(present ? "Ready" : ps ? "Optional" : "Needs files", present ? mint : muted);
            ImGui::TableNextColumn();
            if (ImGui::Button(present ? "Replace files" : "Add files"))
                edit_files(game);
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
    ImGui::EndDisabled();
    if (!editing_files)
        return;
    ImGui::Spacing();
    const bool ps = importing == Game::PlayStation, arcade = importing == Game::Arcade;
    body_text(ps ? "Choose your Japanese PlayStation disc (SLPS-01172) as a CHD or a CUE with its BIN tracks." :
              arcade
                  ? "Choose the folder with sokyugrt.zip and stvbios.zip, or drop the ZIPs here."
                  : "Choose or drop your Saturn BIN folder (Japanese Rev A, T-10616G V2.000).",
              muted);
    if (!feedback.empty())
        body_text(feedback, mint);
    if (import_job.valid()) {
        int n = progress.tracks.load();
        int total = ps ? 32 : arcade ? 3 : 52;
        auto msg = "Checking " + std::to_string(n) + " / " + std::to_string(total);
        ImGui::ProgressBar(float(n) / total, ImVec2(-1, 24), msg.c_str());
        if (button("Cancel import"))
            progress.cancel = true;
    } else {
        if (button(ps ? "Choose disc" : "Choose folder", true))
            browse(ps);
        ImGui::SameLine();
        if (arcade) {
            if (button("Choose ZIP"))
                browse(true);
            ImGui::SameLine();
        }
        if (ps && button("Skip PlayStation")) {
            editing_files = false;
            ps_enabled = false;
            show_page(Page::Disc);
        }
        if (ps) ImGui::SameLine();
        if (button("Paste path"))
            show_path = !show_path;
        if (show_path) {
            ImGui::SetNextItemWidth(-1);
            bool submit = ImGui::InputTextWithHint("##path", "File or folder path", path_input,
                                                   sizeof path_input, ImGuiInputTextFlags_EnterReturnsTrue);
            if (button("Import") || submit)
                start_import(trim(path_input));
        }
    }
}

void Wizard::controls_page() {
    title("Controls");
    for (auto &c : controllers)
        body_text(SDL_GetGamepadName(c.second), mint);
    body_text(feedback.empty() ? "Press a key or controller button to test." : feedback, muted);
    ImGui::Spacing();
    body_text("Move with arrows, D-pad or left stick.");
    struct Row {
        int binding;
        const char *label;
        const char *pad;
        bool show;
    };
    const Row rows[] = {{0, "Start", "Start / Menu", true},
                        {1, "Fire / lock-on", "Left face button", true},
                        {2, "Bomb", "Bottom face button", true},
                        {3, "Switch web", "Right face button", true},
                        {11, "Autofire (Saturn)", "Left shoulder", has_saturn},
                        {10, "Autofire (arcade)", "Right trigger", has_arcade},
                        {8, "Coin (arcade)", "Top face button", has_arcade}};
    if (ImGui::BeginTable("bindings", 3, ImGuiTableFlags_SizingStretchProp)) {
        ImGui::TableSetupColumn("Action", ImGuiTableColumnFlags_WidthStretch, 1.35f);
        ImGui::TableSetupColumn("Keyboard");
        ImGui::TableSetupColumn("Controller");
        ImGui::TableHeadersRow();
        for (const auto &row : rows) {
            if (!row.show)
                continue;
            int i = row.binding;
            ImGui::PushID(i);
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted(row.label);
            ImGui::TableNextColumn();
            auto key = preferences.get("keyboard", binding_keys[i], keyboard_defaults[i]);
            if (key == "Return")
                key = "Enter";
            if (ImGui::Button(binding_index == i && !binding_gamepad ? "Press a key..." : key.c_str(),
                              ImVec2(-1, 0))) {
                binding_index = i;
                binding_gamepad = false;
                feedback = "Press the new key, or Esc to cancel.";
            }
            ImGui::TableNextColumn();
            ImGui::AlignTextToFramePadding();
            if (controllers.empty())
                ImGui::TextUnformatted(row.pad);
            else {
                auto it = controllers.begin();
                auto text = binding_index == i && binding_gamepad
                                ? "Press a button..."
                                : friendly_pad(it->second, gamepad_binding(it->first, i));
                ImGui::PushID("pad");
                if (ImGui::Button(text.c_str(), ImVec2(-1, 0))) {
                    binding_index = i;
                    binding_gamepad = true;
                    trigger_ready[0] = SDL_GetGamepadAxis(it->second, SDL_GAMEPAD_AXIS_LEFT_TRIGGER) < 8000;
                    trigger_ready[1] =
                        SDL_GetGamepadAxis(it->second, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) < 8000;
                    feedback = "Press a button or trigger, or Esc to cancel.";
                }
                ImGui::PopID();
            }
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
    body_text("Select a binding to change it.", muted);
}

void Wizard::picture_page() {
    title("Picture & sound");
    ImGui::Checkbox("Full screen", &fullscreen);
    ImGui::Checkbox("Integer scaling", &integer_scaling);
    if (has_saturn) ImGui::Checkbox("Reduce input lag (Saturn)", &reduce_saturn_input_lag);
    if (has_arcade) ImGui::Checkbox("Reduce sprite lag (ST-V Arcade)", &reduce_arcade_sprite_lag);
    const char *sync[] = {"Off  /  quickest response", "On  /  smooth picture",
                          "Adaptive  /  when supported"};
    ImGui::SetNextItemWidth(292);
    ImGui::Combo("Screen sync (VSync)", &vsync, sync, 3);
#ifdef _WIN32
    const char *reflex_options[] = {"Off", "On", "Boost"};
    ImGui::SetNextItemWidth(292);
    ImGui::Combo("NVIDIA Reflex", &reflex, reflex_options, 3);
    body_text("Requires a supported NVIDIA GPU.", muted);
#endif
    ImGui::Spacing();
    ImGui::SetNextItemWidth(292);
    ImGui::SliderInt("Game volume", &volume, 0, 100, "%d%%");
    if (button("Test speakers"))
        test_audio();
    if (!feedback.empty())
        body_text(feedback, mint);
    if (ImGui::TreeNode("More picture options")) {
        const char *filters[] = {"Off", "Arcade monitor / lighter", "Arcade monitor / detailed"};
        const char *ranks[] = {"Off", "Number", "Graph", "Number and graph"};
        ImGui::SetNextItemWidth(235);
        ImGui::Combo("Screen filter", &crt, filters, 3);
        ImGui::SetNextItemWidth(235);
        ImGui::Combo("Difficulty overlay", &rank, ranks, 4);
        ImGui::TreePop();
    }
}

void Wizard::ready_page() {
    title("Play");
    if (has_saturn && button("Play Saturn", true))
        launch(Game::Saturn);
    if (has_saturn && has_arcade)
        ImGui::SameLine();
    if (has_arcade && button("Play ST-V Arcade", true))
        launch(Game::Arcade);
    if (has_ps && ps_enabled && button("Play PlayStation Special Mode", true))
        launch(Game::PlayStation);
    if (has_saturn || has_arcade) {
        const char *languages[] = {"Japanese", "English (basic)"};
        int language = preferences.get("game", "language", "japanese") == "english";
        ImGui::SetNextItemWidth(180);
        if (ImGui::Combo("Game language", &language, languages, 2)) {
            preferences.set("game", "language", language ? "english" : "japanese");
            try {
                preferences.save();
            } catch (const std::exception &e) {
                error_message = e.what();
                preferences = Preferences(files.home / "settings.ini");
            }
        }
        auto start = preferences.get("keyboard", "start", "Return");
        if (start == "Return")
            start = "Enter";
        auto pad = controllers.empty() ? std::string("Start")
                                       : friendly_pad(controllers.begin()->second,
                                                      gamepad_binding(controllers.begin()->first, 0));
        body_text("Start: " + start + " / " + pad, muted);
        if (has_arcade) {
            auto key = preferences.get("keyboard", "x", "A");
            auto button_name =
                controllers.empty()
                    ? std::string("top face button")
                    : friendly_pad(controllers.begin()->second, gamepad_binding(controllers.begin()->first, 8));
            body_text("Arcade coin: " + key + " / " + button_name, muted);
        }
        ImGui::Spacing();
        if (button("Controls"))
            show_page(Page::Controls);
        ImGui::SameLine();
        if (button("Picture & sound"))
            show_page(Page::Picture);
        ImGui::Spacing();
    }
    if (ImGui::SmallButton("Manage games")) {
        editing_files = false;
        managing_games = true;
        show_page(Page::Disc);
    }
    ImGui::SameLine();
    if (ImGui::SmallButton("Saves & logs")) {
        if (!SDL_OpenURL(folder_url(files.home).c_str()))
            error_message = "Could not open the folder. Your files are in " + files.home.u8string();
    }
}

} // namespace setup
