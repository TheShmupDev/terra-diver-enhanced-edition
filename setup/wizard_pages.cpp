#include "wizard.h"
#include "../src/game_language.h"
#include "../src/gameplay_speed.h"
#include "../src/saturn_bomb_fixes.h"
#include "../src/oubu_setting.h"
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

void Wizard::graphics_page() {
    terra_menu::option_row("Window", window_mode, terra_window::names);
    terra_menu::option_row("Picture size", picture_scale, terra_picture::names);
    const char *filters[] = {"Off", "Lottes", "Royale"};
    terra_menu::option_row("TV filter", crt, filters);
    const char *sync[] = {"Off", "On", "Adaptive"};
    terra_menu::option_row("VSync", vsync, sync);
#ifdef _WIN32
    const char *reflex_options[] = {"Off", "On", "Boost"};
    terra_menu::option_row("NVIDIA Reflex", reflex, reflex_options);
#endif
    if (has_saturn || has_arcade) {
        ImGui::Checkbox(terra_input_delay::label, &reduce_input_delay);
        if (reduce_input_delay) ImGui::Checkbox("Preview combat sprites", &preview_sprites);
    }

    ImGui::Spacing();
    terra_menu::option_row("Rank HUD", rank, terra_rank::display_names);
    terra_menu::option_row("Rank HUD position", rank_location, terra_rank::location_names);
}

void Wizard::sound_page() {
    setting_label(terra_audio::master.label);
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
    if (has_arcade) {
        for (const auto* track : {&enhanced::soundtrack, &enhanced::arcade_soundtrack}) {
            int mix = preferences.get("game", track->key, track->initial ? "true" : "false") == "true";
            const auto* label = track == &enhanced::soundtrack ? "Soundtrack mix (Enhanced)" : track->label;
            if (terra_menu::option_row(label, mix, enhanced::music_mixes))
                save_preference("game", track->key, mix ? "true" : "false");
        }
    }
    if (!feedback.empty())
        body_text(feedback, muted);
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
    if (terra_menu::option_row("Language", language, terra_language::names))
        save_preference("game", "language", terra_language::keys[language]);

    auto option = [&](const char* label, const char* key, bool initial) {
        bool value = preferences.get("game", key, initial ? "true" : "false") == "true";
        if (ImGui::Checkbox(label, &value)) save_preference("game", key, value ? "true" : "false");
    };

    if (has_saturn) {
        option("Fast Saturn loading", "saturn_fast_loading", false);
        option(saturn_bombs::label, saturn_bombs::key, false);
    }
    if (has_arcade) option("Fast ST-V startup", "arcade_quick_boot", true);

    if (has_saturn || has_arcade) {
        bool no_slowdown = terra_speed_setting::from_settings(preferences.get("game", terra_speed_setting::key, ""),
                                                             preferences.get("game", "no_slowdown", ""),
                                                             preferences.get("game", "enhanced_no_slowdown", ""));
        if (ImGui::Checkbox(terra_speed_setting::label, &no_slowdown))
            save_preference("game", terra_speed_setting::key, no_slowdown ? "true" : "false");
    }

    ImGui::SeparatorText("Fourth ship (Ōbu)");
    if (has_oubu) {
        bool enabled = terra_oubu::from_settings(preferences.get("game", terra_oubu::key, ""),
                                               preferences.get("game", "saturn_oubu", ""),
                                               preferences.get("game", "arcade_oubu", ""),
                                               preferences.get("game", "enhanced_oubu", ""));
        if (ImGui::Checkbox(terra_oubu::label, &enabled))
            save_preference("game", terra_oubu::key, enabled ? "true" : "false");
    } else if (button("Install Obu…")) {
        show_page(Page::Files);
    }

    if (has_arcade) {
        ImGui::SeparatorText("ST-V Arcade");
        if (has_saturn)
            option(enhanced::arcade_bullets.label, enhanced::arcade_bullets.key, enhanced::arcade_bullets.initial);
        else
            body_text("Import the Saturn disc to select its bullet graphics.", muted);
        ImGui::SeparatorText(terra_game_title);
        for (const auto& item : enhanced::options) {
            if (item.section != enhanced::Section::Enhancements) continue;
            if (!has_saturn && std::string_view(item.key) == "enhanced_saturn_bullets") {
                body_text("Import the Saturn disc to select its bullet graphics.", muted);
                continue;
            }
            option(item.label, item.key, item.initial);
        }

        ImGui::SeparatorText("Bug fixes (Enhanced Edition only)");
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

} // namespace setup
