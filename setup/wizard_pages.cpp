#include "wizard.h"
#if defined(_WIN32) || defined(__APPLE__)
#include "output_resolution.h"
#include <exception>
#endif
#ifdef _WIN32
#include "renderer_preference.h"
#endif
#include "../src/game_language.h"
#include "../src/gameplay_speed.h"
#include "../src/scoring_fixes.h"
#include "../src/difficulty.h"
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
#if defined(_WIN32) || defined(__APPLE__)
    int selected_output = output_size;
    setting_label("Output resolution");
    if (ImGui::Combo("##output-resolution", &selected_output, output_resolution::names, 2)) {
        try {
            output_resolution::save(files.home, selected_output);
            output_size = selected_output;
            error_message.clear();
        } catch (const std::exception& e) {
            error_message = e.what();
        }
    }
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip) || ImGui::IsItemFocused())
        ImGui::SetTooltip("%s", output_resolution::help);
#endif
    const char *filters[] = {"Off", "Lottes", "Royale"};
    terra_menu::option_row("TV filter", crt, filters);
    const char *sync[] = {"Off", "On", "Adaptive"};
    terra_menu::option_row("VSync", vsync, sync);
#ifdef _WIN32
    int selected_renderer = renderer;
    if (terra_menu::option_row("Renderer", selected_renderer, renderer_preference::names, renderer_preference::help)) {
        try {
            renderer_preference::save(files.home, selected_renderer);
            renderer = selected_renderer;
            error_message.clear();
        } catch (const std::exception& e) {
            error_message = e.what();
        }
    }
    const char *reflex_options[] = {"Off", "On", "Boost"};
    terra_menu::option_row("NVIDIA Reflex", reflex, reflex_options);
#endif
    if (has_saturn || has_arcade) {
        if (ImGui::Checkbox(terra_input_delay::label, &reduce_input_delay))
            input_delay_edited = true;
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip) || ImGui::IsItemFocused())
            ImGui::SetTooltip("%s", terra_input_delay::help);
    }
}

void Wizard::hud_page() {
    terra_menu::option_row("Rank HUD", rank, terra_rank::display_names);
    terra_menu::option_row("Rank HUD position", rank_location, terra_rank::location_names);
    ImGui::Checkbox("Next extend", &next_extend);
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip) || ImGui::IsItemFocused())
        ImGui::SetTooltip("Show the score needed for the next extra life.");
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
        const auto& track = enhanced::arcade_soundtrack;
        int mix = preferences.get("game", track.key, "false") == "true";
        if (terra_menu::option_row(track.label, mix, enhanced::music_mixes))
            save_preference("game", track.key, mix ? "true" : "false");
    }
    if (!feedback.empty())
        body_text(feedback, muted);
}

void Wizard::play_arcade_button() {
    ImGui::PushFont(launcher_japanese ? ImGui::GetFont() : enhanced_font, 20);
    const bool selected = terra_launcher::action(tr("Play Arcade (ST-V)", "アーケード版（ST-V）をプレイ"), true, 52);
    ImGui::PopFont();
    if (selected) launch(Game::Arcade, false);
}

void Wizard::ready_page() {
    if (has_arcade) play_arcade_button();
    else if (terra_launcher::action(tr("Set up Arcade", "アーケード版を準備"), false, 48)) {
        show_page(Page::Files);
        feedback = tr("Import your ST-V ROM and Japanese BIOS ZIPs.", "ST-V版のROMと日本版BIOSのZIPを取り込んでください。");
    }
    if (terra_launcher::action(has_saturn ? tr("Play Sega Saturn", "セガサターン版をプレイ") : tr("Set up Sega Saturn", "セガサターン版を準備"), false, 48)) {
        if (has_saturn) launch(Game::Saturn, false);
        else {
            show_page(Page::Files);
            feedback = tr("Choose your Japanese Rev A disc folder.", "日本版 Rev A ディスクのフォルダーを選んでください。");
        }
    }
    ImGui::Spacing();
    bool fixes = preferences.get("game", terra_scoring::key, "false") == "true";
    if (ImGui::Checkbox(terra_scoring::label, &fixes))
        save_preference("game", terra_scoring::key, fixes ? "true" : "false");
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip) || ImGui::IsItemFocused())
        ImGui::SetTooltip("%s", terra_scoring::help);
    body_text(tr("Applies to both Arcade and Sega Saturn.", "アーケード版とセガサターン版の両方に適用されます。"), muted);
    auto difficulty = [&](bool arcade, const char* label) {
        const auto key = terra_difficulty::key(arcade);
        const auto saved = terra_difficulty::parse(preferences.get("game", key, ""));
        int level = int(saved ? saved : terra_difficulty::normal) - 1;
        if (terra_menu::option_row(label, level, terra_difficulty::names))
            save_preference("game", key, std::to_string(level + 1).c_str());
    };
    if (has_arcade) difficulty(true, "Arcade difficulty");
    if (has_saturn) difficulty(false, "Saturn difficulty");
}

void Wizard::game_settings_page() {
    int language = terra_language::from_setting(preferences.get("game", "language", "japanese"));
    if (terra_menu::option_row("Language", language, terra_language::names))
        save_preference("game", "language", terra_language::keys[language]);

    auto option = [&](const char* label, const char* key, bool initial) {
        bool value = preferences.get("game", key, initial ? "true" : "false") == "true";
        if (ImGui::Checkbox(label, &value)) save_preference("game", key, value ? "true" : "false");
    };

    if (has_saturn) option("Fast Saturn loading", "saturn_fast_loading", false);
    if (has_arcade) option("Fast ST-V startup", "arcade_quick_boot", true);

    if (has_saturn || has_arcade) {
        bool no_slowdown = terra_speed_setting::from_settings(preferences.get("game", terra_speed_setting::key, ""),
                                                             preferences.get("game", "no_slowdown", ""),
                                                             preferences.get("game", "enhanced_no_slowdown", ""));
        if (ImGui::Checkbox(terra_speed_setting::label, &no_slowdown))
            save_preference("game", terra_speed_setting::key, no_slowdown ? "true" : "false");
    }

    ImGui::SeparatorText(terra_oubu::heading);
    if (has_oubu) {
        bool enabled = terra_oubu::from_settings(preferences.get("game", terra_oubu::key, ""),
                                               preferences.get("game", "saturn_oubu", ""),
                                               preferences.get("game", "arcade_oubu", ""),
                                               preferences.get("game", "enhanced_oubu", ""));
        if (ImGui::Checkbox(terra_oubu::launcher_label, &enabled))
            save_preference("game", terra_oubu::key, enabled ? "true" : "false");
    } else if (button(terra_oubu::install_label)) {
        show_page(Page::Files);
    }

    if (has_arcade) {
        ImGui::SeparatorText("Arcade");
        if (has_saturn)
            option(enhanced::arcade_bullets.label, enhanced::arcade_bullets.key, enhanced::arcade_bullets.initial);
        else
            body_text("Import the Saturn disc to select its bullet graphics.", muted);

        if (preferences.get("game", terra_scoring::key, "false") == "true" &&
            ImGui::TreeNode("Advanced Arcade bomb fixes")) {
            for (const auto& item : enhanced::options) {
                if (item.section == enhanced::Section::BugFixes) option(item.label, item.key, item.initial);
            }
            ImGui::TreePop();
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
