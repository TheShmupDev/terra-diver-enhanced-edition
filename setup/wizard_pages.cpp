#include "wizard.h"
#include "../src/game_language.h"
#include "../src/stv/enhanced_options.h"
#include "wizard_widgets.h"
#include "../src/desktop/launcher_menu.h"

namespace setup {
// Keep values in a single column, including when the window is narrow.
static void setting_label(const char *name) {
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(name);
    ImGui::SameLine(184);
    ImGui::SetNextItemWidth(-1);
}

void Wizard::picture_page() {
    setting_label("Window");
    ImGui::Combo("##window", &window_mode, terra_window::names, IM_ARRAYSIZE(terra_window::names));
    const char *filters[] = {"Off", "Lottes", "Royale"};
    setting_label("TV filter");
    ImGui::Combo("##filter", &crt, filters, 3);
    setting_label("Master volume");
    ImGui::SliderInt("##volume", &volume, 0, 100, "%d%%");
    ImGui::SetCursorPosX(184);
    if (button("Test sound"))
        test_audio();
    for (int i = 0; i < terra_audio::Count; ++i) {
        const auto& control = terra_audio::controls[i];
        setting_label(control.label);
        ImGui::PushID(control.key);
        ImGui::SliderInt("##level", &channel_volume[i], 0, 100, "%d%%");
        ImGui::PopID();
    }
    bool music = preferences.get("audio", "menu_music", "true") == "true";
    if (ImGui::Checkbox("Play Saturn disc music in pause menus", &music))
        save_preference("audio", "menu_music", music ? "true" : "false");
    if (!feedback.empty())
        body_text(feedback, muted);
    ImGui::Spacing();
    const char *ranks[] = {"Off", "Number", "Graph", "Both"};
    const char *sync[] = {"Off", "On", "Adaptive"};
    setting_label("Rank HUD");
    ImGui::Combo("##rank", &rank, ranks, 4);
    setting_label("Rank HUD position");
    ImGui::Combo("##rank-location", &rank_location, terra_rank::location_names, IM_ARRAYSIZE(terra_rank::location_names));
    setting_label("Screen sync");
    ImGui::Combo("##sync", &vsync, sync, 3);
#ifdef _WIN32
    const char *reflex_options[] = {"Off", "On", "Boost"};
    setting_label("NVIDIA Reflex");
    ImGui::Combo("##reflex", &reflex, reflex_options, 3);
#endif
    setting_label("Picture size");
    ImGui::Combo("##picture-size", &picture_scale, terra_picture::names, IM_ARRAYSIZE(terra_picture::names));
    if (has_saturn)
        ImGui::Checkbox("Reduce input lag (Saturn)", &reduce_saturn_input_lag);
    if (has_arcade)
        ImGui::Checkbox("Reduce sprite lag (Arcade)", &reduce_arcade_sprite_lag);
    if ((has_saturn && reduce_saturn_input_lag) || (has_arcade && reduce_arcade_sprite_lag))
        ImGui::Checkbox("Preview combat sprites", &preview_sprites);
}

void Wizard::play_enhanced_button() {
    ImGui::PushFont(enhanced_font, 20);
    const bool selected = terra_launcher::action(terra_play_label.c_str(), true, 52);
    ImGui::PopFont();
    if (selected) launch(Game::Arcade, false, {}, false, true);
}

void Wizard::ready_page() {
    if (has_arcade) {
        play_enhanced_button();
        if (terra_launcher::action("Play ST-V Arcade", false, 48)) launch(Game::Arcade, false);
    }
    if (terra_launcher::action(has_saturn ? "Play Sega Saturn" : "Set up Sega Saturn", false, 48)) {
        if (has_saturn) launch(Game::Saturn, false);
        else {
            show_page(Page::Files);
            feedback = "Download Sega Saturn or choose your Japanese Rev A disc folder.";
        }
    }
    if (!has_arcade) {
        const bool enhanced = terra_launcher::action("Set up Terra Diver Enhanced Edition", false, 48);
        const bool arcade = terra_launcher::action("Set up ST-V Arcade", false, 48);
        if (enhanced || arcade) {
            show_page(Page::Files);
            feedback = "Download ST-V Arcade or import its ZIP files. Enhanced Edition uses the same files.";
        }
    }
}

void Wizard::game_settings_page() {
    int language = terra_language::from_setting(preferences.get("game", "language", "japanese"));
    setting_label("Language");
    if (ImGui::Combo("##game-language", &language, terra_language::names, terra_language::Count))
        save_preference("game", "language", terra_language::keys[language]);

    if (has_saturn) {
        bool fast = preferences.get("game", "saturn_fast_loading", "false") == "true";
        if (ImGui::Checkbox("Fast Saturn loading", &fast))
            save_preference("game", "saturn_fast_loading", fast ? "true" : "false");
    }
    if (has_arcade) {
        bool quick = preferences.get("game", "arcade_quick_boot", "true") == "true";
        if (ImGui::Checkbox("Fast ST-V startup", &quick)) save_preference("game", "arcade_quick_boot", quick ? "true" : "false");

        ImGui::SeparatorText(terra_game_title);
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
        option("Prevent arcade slowdown", "enhanced_no_slowdown", false);
        if (has_oubu) option("Fourth ship (Obu)", "enhanced_oubu", true);
        else body_text("Install Obu on the Experimental tab to fly the fourth ship.", muted);

        ImGui::SeparatorText("Bug fixes");
        for (const auto& item : enhanced::options) {
            if (item.section == enhanced::Section::BugFixes) option(item.label, item.key, item.initial);
        }
    }
}

void Wizard::save_preference(const char *section, const char *key, const char *value) {
    try {
        auto updated = preferences;
        updated.set(section, key, value);
        if (std::string_view(key) == "replay_uploads" && std::string_view(value) == "false")
            updated.set("online", "score_uploads", "false");
        if (!updated.get("online", "automatic_scores", "").empty() && std::string_view(value) == "false" &&
            (std::string_view(key) == "score_uploads" || std::string_view(key) == "replay_uploads"))
            updated.set("online", "automatic_scores", "off");
        updated.save();
        preferences = std::move(updated);
        error_message.clear();
    } catch (const std::exception &e) {
        error_message = e.what();
    }
}

void Wizard::experimental_page() {
    if (button("Pilot")) show_page(Page::Pilot);
    ImGui::Spacing();
    body_text("Online leaderboards");
    auto online_toggle = [&](const char *label, const char *key) {
        bool enabled = preferences.online_enabled(key);
        if (ImGui::Checkbox(label, &enabled)) {
            save_preference("online", key, enabled ? "true" : "false");
            submit_score = preferences.online_enabled("score_uploads");
        }
    };
    ImGui::BeginDisabled(dialog_open() || import_job.valid() || !dropped_paths.empty());
    if (button("View leaderboard", false, {0, 0})) show_page(Page::OnlineReplays);
    ImGui::EndDisabled();
    if (preferences.score_queue().empty()) {
        online_toggle("Allow replay uploads", "replay_uploads");
        ImGui::SameLine(200);
        ImGui::BeginDisabled(!preferences.online_enabled("replay_uploads"));
        online_toggle("Allow score uploads", "score_uploads");
        ImGui::EndDisabled();
    }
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
    if (!has_saturn && !has_arcade) body_text("Installed. Add an edition on the Files tab to play.", accent);
    auto ship_toggle = [&](const char *label, const char *key) {
        bool enabled = preferences.get("game", key, "false") == "true";
        if (ImGui::Checkbox(label, &enabled)) save_preference("game", key, enabled ? "true" : "false");
    };
    if (has_saturn) ship_toggle("Enable in Saturn", "saturn_oubu");
    if (has_arcade) ship_toggle("Enable in ST-V Arcade", "arcade_oubu");
}

} // namespace setup
