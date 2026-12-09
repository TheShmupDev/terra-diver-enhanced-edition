#include "wizard.h"
#include "../src/desktop/crt_modes.h"
#include "../src/desktop/hitbox_style.h"
#include <exception>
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
    const auto now = SDL_GetTicks();
    if (now >= output_modes_refresh || SDL_GetDisplayForWindow(window) != output_modes.id) {
        output_modes = output_resolution::modes_for_window(window);
        output_modes_refresh = now + 1000;
    }
    const auto native = output_resolution::native_mode;
    const auto* native_name = tr("Native", "ネイティブ");
    const bool fallback = !output_resolution::available(output_modes, output_size);
    const auto current = fallback ? native : output_size;
    const auto preview = current == native ? std::string(native_name) : output_resolution::label(current);
    setting_label(tr("Output resolution", "出力解像度"));
    const bool choosing = ImGui::BeginCombo("##output-resolution", preview.c_str(), ImGuiComboFlags_HeightRegular);
    const bool tooltip = ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip) || ImGui::IsItemFocused();
    if (choosing) {
        auto option = [&](output_resolution::Mode mode, const char* name) {
            const bool selected = mode == current;
            if (ImGui::Selectable(name, selected) && !(mode == output_size)) {
                try {
                    output_resolution::save_mode(files.home, mode);
                    output_size = mode;
                    error_message.clear();
                } catch (const std::exception& e) {
                    error_message = e.what();
                }
            }
            if (selected) ImGui::SetItemDefaultFocus();
        };
        option(native, native_name);
        for (const auto mode : output_modes.modes)
            option(mode, output_resolution::label(mode).c_str());
        ImGui::EndCombo();
    } else if (tooltip) {
        ImGui::SetTooltip("%s", tr("Sizes come from this display. This changes the game's render size, not the display or CRT signal.",
                                   "この画面が対応する解像度です。ゲームの描画だけを変えます。画面やCRTの信号は変わりません。"));
    }
    if (fallback)
        body_text(tr("Saved resolution is unavailable on this display. Using Native.",
                     "保存した解像度はこの画面では利用できません。ネイティブで表示します。"), muted);
    int preset = terra_crt::menu_index(terra_crt::Choice(crt));
    if (terra_menu::option_row(tr("TV filter", "テレビフィルター"), preset, terra_crt::menu_names))
        crt = terra_crt::menu_order[preset];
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
    const char* displays[] = {tr("Off", "オフ"), tr("Number", "数値"), tr("Graph", "グラフ"), tr("Both", "両方")};
    const char* positions[] = {tr("Bottom left", "左下"), tr("Bottom right", "右下"), tr("Top center", "上中央")};
    terra_menu::option_row(tr("Rank HUD", "ランク表示"), rank, displays);
    const char* units[] = {tr("Absolute", "実数"), tr("Percentage", "割合")};
    terra_menu::option_row(tr("Rank units", "ランクの単位"), rank_units, units,
                           tr(terra_rank::units_help, "ゲームの難易度は変わりません。"));
    terra_menu::option_row(tr("Rank HUD position", "ランクの位置"), rank_location, positions);
    const char* off_on[] = {tr("Off", "オフ"), tr("On", "オン")};
    int extend = next_extend;
    if (terra_menu::option_row(tr("Next extend", "次のエクステンド"), extend, off_on,
                               tr("Show the score needed for the next extra life.", "次のエクステンドに必要な得点を表示します。")))
        next_extend = extend != 0;
    int boxes = preferences.get("display", "hitboxes", "false") == "true";
    if (terra_menu::option_row(tr("Hitboxes", "当たり判定"), boxes, off_on,
                               tr("Show attack and damage areas. F10 switches this on or off during play.",
                                  "攻撃やダメージの当たり判定を表示します。プレイ中はF10で切り替えます。")))
        save_preference("display", "hitboxes", boxes ? "true" : "false");
    if (preferences.get("display", "hitboxes", "false") == "true") {
        const char* style_names[] = {tr(terra_hitboxes::style_names[0], "細い線"), tr(terra_hitboxes::style_names[1], "太い線"),
                                     tr(terra_hitboxes::style_names[2], "塗りつぶし")};
        int style = static_cast<int>(terra_hitboxes::style_from_setting(preferences.get("display", terra_hitboxes::style_key, "")));
        if (terra_menu::option_row(tr("Hitbox style", "判定の表示方法"), style, style_names,
                                   tr("Change the overlay only. Filled shapes are translucent.", "表示だけを変えます。塗りつぶしは半透明です。")))
            save_preference("display", terra_hitboxes::style_key, terra_hitboxes::style_values[style]);
    }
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

// Edition selection is separate from launching, so arrow keys, Enter and
// controller navigation can't accidentally start the other game.
void Wizard::ready_page() {
    if (!play_edition) play_edition = has_arcade ? Game::Arcade : Game::Saturn;

    const float gap = ImGui::GetStyle().ItemSpacing.x;
    const float half = (ImGui::GetContentRegionAvail().x - gap) * .5f;
    auto edition_button = [&](Game edition, const char* label) {
        const bool active = *play_edition == edition;
        if (active) ImGui::PushStyleColor(ImGuiCol_Button, IM_COL32(49, 65, 96, 255));
        if (ImGui::Button(label, {half, 44})) play_edition = edition;
        if (active) {
            ImGui::PopStyleColor();
            const auto a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
            ImGui::GetWindowDrawList()->AddRectFilled({a.x, b.y - 3.f}, b, ImGui::GetColorU32(accent));
        }
    };
    edition_button(Game::Arcade, tr("Arcade (ST-V)", "アーケード版（ST-V）"));
    ImGui::SameLine();
    edition_button(Game::Saturn, tr("Sega Saturn", "セガサターン版"));

    const bool arcade = *play_edition == Game::Arcade;
    const bool installed = arcade ? has_arcade : has_saturn;
    const auto key = terra_difficulty::key(arcade);
    const auto saved = terra_difficulty::parse(preferences.get("game", key, ""));
    const unsigned level = saved ? saved : terra_difficulty::normal;
    const char* difficulty[] = {"1", "2", "3", arcade ? tr("4 (Arcade default)", "4（アーケード標準）") : tr("4 (Normal)", "4（標準）"),
                                arcade ? "5" : tr("5 (Arcade equivalent)", "5（アーケード相当）"), "6", "7", "8"};
    ImGui::Spacing();
    setting_label(tr("Difficulty", "難易度"));
    if (ImGui::BeginCombo("##play-difficulty", difficulty[level - 1])) {
        for (unsigned i = 0; i < terra_difficulty::count; ++i) {
            if (ImGui::Selectable(difficulty[i], i + 1 == level))
                save_preference("game", key, std::to_string(i + 1).c_str());
            if (i + 1 == level) ImGui::SetItemDefaultFocus();
        }
        ImGui::EndCombo();
    }

    ImGui::Spacing();
    bool fixes = preferences.get("game", terra_scoring::key, "false") == "true";
    if (ImGui::Checkbox(tr("Bomb scoring fixes", "ボムの得点修正"), &fixes))
        save_preference("game", terra_scoring::key, fixes ? "true" : "false");
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip) || ImGui::IsItemFocused())
        ImGui::SetTooltip("%s", tr("Fix bomb scoring and stock in both editions.", "両方のバージョンでボムの得点と所持数を修正します。"));
    ImGui::Spacing();
    if (installed) {
        ImGui::PushStyleColor(ImGuiCol_Button, IM_COL32(106, 221, 167, 255));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, IM_COL32(145, 240, 192, 255));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, IM_COL32(79, 186, 143, 255));
        ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(11, 34, 31, 255));
        const bool go = ImGui::Button(arcade ? tr("Launch Terra Diver (Arcade)", "Terra Diver を起動（アーケード版）")
                                              : tr("Launch Terra Diver (Saturn)", "Terra Diver を起動（サターン版）"), {-1, 52});
        ImGui::PopStyleColor(4);
        if (go) launch(*play_edition, false);
    } else {
        body_text(arcade ? tr("Arcade files haven't been added yet.", "アーケード版のデータは未登録です。")
                         : tr("Saturn files haven't been added yet.", "サターン版のデータは未登録です。"), muted);
        if (button(arcade ? tr("Set up Arcade", "アーケード版を準備") : tr("Set up Sega Saturn", "セガサターン版を準備"),
                   false, {-1, 46})) {
            show_page(Page::Files);
            focus_file_edition = play_edition;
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
