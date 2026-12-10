#include "settings_reset.h"
#include "wizard.h"
#include "../src/desktop/crt_modes.h"
#include "../src/desktop/hitbox_style.h"
#include "../src/desktop/point_display.h"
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
#include "../src/desktop/window_size_sdl.h"

namespace setup {
// Keep values in a single column, including when the window is narrow.
static void setting_label(const char *name) {
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(name);
    ImGui::SameLine(std::max(184.f, ImGui::CalcTextSize(name).x + ImGui::GetStyle().ItemSpacing.x));
    ImGui::SetNextItemWidth(-1);
}

void Wizard::graphics_page() {
    terra_menu::option_row("Window", window_mode, terra_window::names);
    if (window_mode == terra_window::Windowed) {
        using namespace terra_window_size;
        const auto raw = preferences.get("display", key, legacy);
        const auto saved = parse(raw, number(preferences.get("display", "scale", "3")));
        const auto usable = usable_client(window);
        const auto size = client_for(saved);
        const auto display_name = [&](Choice choice) {
            if (choice.multiplier) return label(choice);
            const auto* custom = tr("Custom", "カスタム");
            return valid(choice.custom) ? std::string(custom) + " (" + size_label(choice.custom) + ")" : std::string(custom);
        };
        setting_label(tr("Window size", "ウィンドウの大きさ"));
        if (combo_with_tooltip("##game-window-size", display_name(saved).c_str(),
                tr("Game window only. Choose Custom to resize it by dragging.",
                   "ゲームのウィンドウだけを変えます。カスタムはドラッグで調整できます。"),
                ImGuiComboFlags_HeightRegular)) {
            auto option = [&](Choice proposed) {
                const bool enabled = !proposed.multiplier || fits(client_for(proposed), usable);
                const bool selected = proposed == saved;
                ImGui::BeginDisabled(!enabled);
                if (ImGui::Selectable(display_name(proposed).c_str(), selected) && !selected)
                    save_preference("display", key, encode(proposed).c_str());
                if (selected && enabled) ImGui::SetItemDefaultFocus();
                if (!enabled) item_tooltip(tr("This size does not fit the current display.",
                                             "この画面には収まらない大きさです。"), true);
                ImGui::EndDisabled();
            };
            option({0, saved.multiplier ? Size{} : saved.custom});
            for (int multiplier = 1; multiplier <= max_multiplier; ++multiplier)
                option({multiplier, {}});
            ImGui::EndCombo();
        }
        if (valid(usable) && valid(size) && !fits(size, usable))
            body_text(tr("Saved size is too large for this display. The game uses a smaller window.",
                         "保存した大きさはこの画面に収まらないため、小さいウィンドウで表示します。"), muted);
    } else {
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
        setting_label(tr("Fullscreen resolution", "全画面の解像度"));
        if (combo_with_tooltip("##output-resolution", preview.c_str(),
                tr("Changes the game's fullscreen render size, not the display or CRT signal.",
                   "この画面が対応する解像度です。ゲームの描画だけを変えます。画面やCRTの信号は変わりません。"),
                ImGuiComboFlags_HeightRegular)) {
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
        }
        if (fallback)
            body_text(tr("Saved resolution is unavailable on this display. Using Native.",
                         "保存した解像度はこの画面では利用できません。ネイティブで表示します。"), muted);
    }
    terra_menu::option_row("Picture size", picture_scale, terra_picture::names);
    int preset = terra_crt::menu_index(terra_crt::Choice(crt));
    if (terra_menu::option_row(tr("TV filter", "テレビフィルター"), preset, terra_crt::menu_names)) {
        crt = terra_crt::menu_order[preset];
    }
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
        item_tooltip(terra_input_delay::help);
    }
}

void Wizard::hud_page() {
    using terra_extend::Position;
    using terra_extend::slot_blocked;
    const auto* move_extend = tr("This spot is used by Next Extend. Move it or choose another Rank position.",
                                 "次のエクステンドが使用中です。別の位置を選んでください。");

    ImGui::SeparatorText(tr("Rank", "ランク"));
    ImGui::PushID("rank-section");
    auto rank_display = terra_rank::Display(rank);
    auto rank_position = terra_rank::Location(rank_location);
    auto effective_fps = [&] { return terra_fps::visible(fps_position, rank_display, rank_position, next_extend_position); };
    const auto* move_fps = tr("This spot is used by the FPS counter.", "FPS表示が使用中です。");
    const bool rank_fps_blocked = slot_blocked(effective_fps(), terra_rank::Display::Number, rank_position);
    const auto display_blocked = slot_blocked(next_extend_position, terra_rank::Display::Number, rank_position) || rank_fps_blocked;
    // An imported conflict can leave Rank active (the game hides Extend).
    // Leave the current Rank selection bright as a no-op; block new conflicts.
    const bool can_display[] = {true, !display_blocked || rank_display == terra_rank::Display::Number,
        !display_blocked || rank_display == terra_rank::Display::Graph, !display_blocked || rank_display == terra_rank::Display::Both};
    const char* displays[] = {tr("Off", "オフ"), tr("Number", "数値"), tr("Graph", "グラフ"), tr("Both", "両方")};
    if (terra_menu::option_row(tr("Display", "表示"), rank, displays,
                              tr("Shows Rank as a number, a graph, or both.", "ランクを数値、グラフ、または両方で表示します。"), can_display, rank_fps_blocked ? move_fps : move_extend)) {
        rank_display = terra_rank::Display(rank);
        refresh_next_extend_choice();
    }
    const char* units[] = {tr("Absolute", "実数"), tr("Percentage", "割合")};
    terra_menu::option_row(tr("Units", "単位"), rank_units, units,
                           tr("Absolute shows 0–255. Percentage scales it to 0–100. The game's difficulty is unchanged.",
                              "実数は0〜255、割合は0〜100で表示します。難易度は変わりません。"));
    const char* positions[] = {tr("Bottom left", "左下"), tr("Bottom right", "右下"), tr("Top centre", "上中央")};
    bool can_place_rank[3]{};
    for (int i = 0; i < 3; ++i)
        can_place_rank[i] = (!slot_blocked(next_extend_position, terra_rank::Display::Number, terra_rank::Location(i)) ||
                             (i == rank_location && rank_display != terra_rank::Display::Off)) &&
                            !slot_blocked(effective_fps(), rank_display, terra_rank::Location(i));
    if (terra_menu::option_row(tr("Position", "位置"), rank_location, positions,
                              tr("Place Rank inside the game picture.", "ゲーム画面の中でランクの位置を選びます。"), can_place_rank, tr("Next Extend or FPS uses that position.", "次のエクステンドまたはFPS表示が使用中です。"))) {
        rank_position = terra_rank::Location(rank_location);
        refresh_next_extend_choice();
    }
    ImGui::PopID();

    ImGui::Spacing();
    ImGui::SeparatorText(tr("Next Extend", "次のエクステンド"));
    ImGui::PushID("extend-section");
    const char* extend_positions[] = {tr("Off", "オフ"), tr("Top centre", "上中央"), tr("Bottom left", "左下"), tr("Bottom right", "右下")};
    bool can_place_extend[4]{};
    for (int i = 0; i < 4; ++i)
        can_place_extend[i] = !slot_blocked(Position(i), rank_display, rank_position) &&
            (Position(i) == Position::Off || Position(i) != effective_fps());
    const bool existing_conflict = !can_place_extend[int(next_extend_position)];
    // Legacy/imported profiles can contain a conflict: match the game's rendered
    // fallback without capturing a new preference until the player chooses one.
    int extend = existing_conflict ? -1 : int(next_extend_position);
    if (terra_menu::option_row(tr("Position", "位置"), extend, extend_positions,
                               tr("Shows the score needed for the next extra life. Off hides it.",
                                  "次のエクステンドに必要な得点を表示します。オフで非表示にします。"),
                               can_place_extend, tr("Rank or FPS uses that position.", "ランクまたはFPS表示が使用中です。"))) {
        next_extend_position = Position(extend);
        next_extend_edited = true;
    } else if (existing_conflict) {
        body_text(tr("Next Extend is hidden. Its saved position is used by Rank.",
                     "ランク表示と位置が重なっているため、次のエクステンドは非表示です。"), muted);
    }
    ImGui::PopID();

    ImGui::Spacing();
    ImGui::SeparatorText(tr("FPS counter", "FPS表示"));
    ImGui::PushID("fps-section");
    bool can_place_fps[4]{};
    for (int i = 0; i < 4; ++i)
        can_place_fps[i] = !terra_fps::occupied(Position(i), rank_display, rank_position, next_extend_position);
    const bool fps_hidden = !can_place_fps[int(fps_position)];
    int fps = fps_hidden ? -1 : int(fps_position);
    if (terra_menu::option_row(tr("Position", "位置"), fps, extend_positions,
                              tr("Game updates per second, not the display refresh rate.",
                                 "ゲーム内の毎秒の更新回数を表示します。"),
                              can_place_fps, tr("Rank or Next Extend uses that position.",
                                                "ランクまたは次のエクステンドが使用中です。")))
        fps_position = Position(fps);
    else if (fps_hidden)
        body_text(tr("FPS counter is hidden. Its saved position is in use.", "位置が重なっているため、FPSは非表示です。"), muted);
    ImGui::PopID();

    ImGui::Spacing();
    ImGui::SeparatorText(tr("Hitboxes", "当たり判定"));
    ImGui::PushID("hitboxes-section");
    const char* off_on[] = {tr("Off", "オフ"), tr("On", "オン")};
    int boxes = preferences.get("display", "hitboxes", "false") == "true";
    if (terra_menu::option_row(tr("Visibility", "表示"), boxes, off_on,
                               tr("Show attack and damage areas. F10 switches this on or off during play.",
                                  "攻撃やダメージの当たり判定を表示します。プレイ中はF10で切り替えます。")))
        save_preference("display", "hitboxes", boxes ? "true" : "false");
    if (preferences.get("display", "hitboxes", "false") == "true") {
        const char* style_names[] = {tr(terra_hitboxes::style_names[0], "細い線"), tr(terra_hitboxes::style_names[1], "太い線"),
                                     tr(terra_hitboxes::style_names[2], "塗りつぶし")};
        int style = static_cast<int>(terra_hitboxes::style_from_setting(preferences.get("display", terra_hitboxes::style_key, "")));
        if (terra_menu::option_row(tr("Style", "表示方法"), style, style_names,
                                   tr("Choose thin lines, thick outlines, or translucent fill.",
                                      "細い線、太い線、半透明の塗りつぶしから選べます。")))
            save_preference("display", terra_hitboxes::style_key, terra_hitboxes::style_values[style]);
    }
    ImGui::PopID();

    ImGui::Spacing();
    ImGui::SeparatorText(tr("Point Display", "得点表示"));
    ImGui::PushID("point-display-section");
    using namespace terra_point_display;
    int base_points = preferences.get("display", base_key, "false") == "true";
    if (terra_menu::option_row(tr(base_label, "敵の基本点"), base_points, off_on,
                               tr("Show the enemy’s base point value above it during play.",
                                  "プレイ中に敵の上へ基本点を表示します。")))
        save_preference("display", base_key, base_points ? "true" : "false");
    int awarded_points = preferences.get("display", awarded_key, "false") == "true";
    if (terra_menu::option_row(tr(awarded_label, "撃破時の獲得点"), awarded_points, off_on,
                               tr("Show the points you earned where you defeated an enemy.",
                                  "敵を倒した場所に獲得点を表示します。")))
        save_preference("display", awarded_key, awarded_points ? "true" : "false");
    int pickup_points = preferences.get("display", pickup_key, "false") == "true";
    if (terra_menu::option_row(tr(pickup_label, pickup_label_ja), pickup_points, off_on,
                               tr(pickup_help, pickup_help_ja)))
        save_preference("display", pickup_key, pickup_points ? "true" : "false");
    ImGui::PopID();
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
        int mix = preferences.get("game", track.key, track.initial ? "true" : "false") == "true";
        const char* mixes[] = {tr(enhanced::music_mixes[0], "アーケード版"), tr(enhanced::music_mixes[1], "サターン版")};
        if (terra_menu::option_row(tr(track.label, "アーケード版のBGMバランス"), mix, mixes,
                                   tr(enhanced::arcade_soundtrack_help, "アーケード版のBGMの音量バランスを変えます。サターン版のディスクは不要です。")))
            save_preference("game", track.key, mix ? "true" : "false");
    }
    if (!feedback.empty())
        body_text(feedback, muted);
}

// Keep this one segmented style and activation model for both Play settings.
static bool play_segment(const char* label, ImVec2 size, bool selected, bool reference = false) {
    if (selected) ImGui::PushStyleColor(ImGuiCol_Button, IM_COL32(49, 65, 96, 255));
    const bool clicked = ImGui::Button(label, size);
    if (selected) ImGui::PopStyleColor();
    const auto a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
    auto* draw = ImGui::GetWindowDrawList();
    const auto mark = ImGui::GetColorU32(accent);
    if (selected) draw->AddRectFilled({a.x, b.y - 3.f}, b, mark);
    if (reference) draw->AddCircleFilled({b.x - 7.f, a.y + 7.f}, 2.5f, mark, 8);
    return clicked;
}

// Edition selection is separate from launching, so arrow keys, Enter and
// controller navigation can't accidentally start the other game.
void Wizard::ready_page() {
    sync_play_edition();
    if (!play_edition) return;

    const float gap = ImGui::GetStyle().ItemSpacing.x;
    const float half = (ImGui::GetContentRegionAvail().x - gap) * .5f;
    auto edition_button = [&](Game edition, const char* label) {
        const bool active = *play_edition == edition;
        if (active) ImGui::PushStyleColor(ImGuiCol_Button, IM_COL32(49, 65, 96, 255));
        if (ImGui::Button(label, {half, 44})) {
            play_edition = edition;
            play_edition_chosen = true;
        }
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
    constexpr float segment_gap = 4.f;
    ImGui::Spacing();
    ImGui::AlignTextToFramePadding();
    const auto* scoring_label = tr(terra_scoring::label, terra_scoring::label_ja);
    ImGui::TextUnformatted(scoring_label);
    ImGui::SameLine(0, 16.f);
    const auto scoring = terra_scoring::from_settings(preferences.get("game", terra_scoring::key, ""),
        preferences.get("game", "enhanced_bonus_step", ""), preferences.get("game", "enhanced_bonus_cap", ""),
        preferences.get("game", "enhanced_bomb_stock", ""));
    const bool fixes = scoring.fixed;
    const auto* original = tr("Original", "オリジナル");
    const auto* fixed = tr("Fixed", "修正版");
    const float score_width = std::max(ImGui::CalcTextSize(original).x, ImGui::CalcTextSize(fixed).x) + 24.f;
    if (play_segment(original, {score_width, 38.f}, !fixes) && fixes)
        save_preference("game", terra_scoring::key, "false");
    ImGui::SameLine(0, segment_gap);
    if (play_segment(fixed, {score_width, 38.f}, fixes) && !fixes)
        save_preference("game", terra_scoring::key, "true");
    constexpr float play_detail_size = 14.f;
    ImGui::PushFont(nullptr, play_detail_size);
    body_text(tr("Original keeps released Arcade/Saturn rules. Fixed restores intended bomb scoring.",
                 "オリジナルは発売時のアーケード/サターンのルールです。修正版は本来のボムの得点に直します。"), muted);
    body_text(tr("Restores skipped bomb bonuses, caps each at 32,000, and lets you carry more than seven bombs.",
                 "抜けていたボムボーナスが入り、1回の上限は32,000点です。ボムを8個以上持てます。"), muted);
    if (scoring.legacy_partial)
        body_text(tr("Older individual settings were mixed, so Original is active. Choose Fixed to enable all three.",
                     "以前の個別設定が混在しているため、オリジナルを使用します。すべて有効にするには修正版を選んでください。"), muted);
    ImGui::PopFont();

    ImGui::Spacing();
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(tr(terra_speed_setting::label, terra_speed_setting::label_ja));
    ImGui::SameLine(0, 16.f);
    const auto* slowdown_original = tr(terra_speed_setting::names[0], terra_speed_setting::names_ja[0]);
    const auto* slowdown_none = tr(terra_speed_setting::names[1], terra_speed_setting::names_ja[1]);
    const ImVec2 slowdown_button{std::max(score_width, ImGui::CalcTextSize(slowdown_none).x + 24.f), 38.f};
    const bool no_slowdown = terra_speed_setting::from_settings(
        preferences.get("game", terra_speed_setting::key, ""), preferences.get("game", "no_slowdown", ""),
        preferences.get("game", "enhanced_no_slowdown", ""));
    ImGui::PushID("play-slowdown");
    if (play_segment(slowdown_original, slowdown_button, !no_slowdown) && no_slowdown)
        save_preference("game", terra_speed_setting::key, "false");
    ImGui::SameLine(0, segment_gap);
    if (play_segment(slowdown_none, slowdown_button, no_slowdown) && !no_slowdown)
        save_preference("game", terra_speed_setting::key, "true");
    ImGui::PopID();
    ImGui::Dummy({0.f, 12.f});
    if (installed) {
        const bool go = terra_launcher::play_button(
            arcade ? tr("Launch Terra Diver (Arcade)", "Terra Diver を起動（アーケード版）")
                   : tr("Launch Terra Diver (Saturn)", "Terra Diver を起動（サターン版）"), {-1, 52});
        const auto pilot = preferences.leaderboard_name();
        const auto prefix = pilot.empty() ? std::string(tr("(No pilot set up, ", "（パイロット未設定、"))
            : std::string(tr("(Pilot: ", "（パイロット：")) + pilot + tr(", ", "、");
        const auto* link = tr("Change pilot", "変更する");
        const auto* suffix = tr(")", "）");
        ImGui::PushFont(nullptr, 16.f);
        const float available = ImGui::GetContentRegionAvail().x;
        const float link_width = ImGui::CalcTextSize(link).x + ImGui::CalcTextSize(suffix).x;
        const float line_width = ImGui::CalcTextSize(prefix.c_str()).x + link_width;
        const auto centre = [&](float width) {
            ImGui::SetCursorPosX(ImGui::GetCursorPosX() + std::max(0.f, (available - width) * .5f));
        };
        if (line_width <= available) {
            centre(line_width);
            ImGui::TextColored(muted, "%s", prefix.c_str());
            ImGui::SameLine(0.f, 0.f);
        } else {
            body_text(prefix, muted);
            centre(link_width);
        }
        ImGui::PushStyleColor(ImGuiCol_TextLink, accent);
        const bool open_pilot = ImGui::TextLink(link);
        ImGui::PopStyleColor();
        ImGui::SameLine(0.f, 0.f);
        ImGui::TextColored(muted, "%s", suffix);
        ImGui::PopFont();
        ImGui::PushFont(nullptr, play_detail_size);
        const auto* share = sharing_scores()
            ? tr("Share scores and replays: On", "スコアとリプレイの公開：オン")
            : tr("Share scores and replays: Off", "スコアとリプレイの公開：オフ");
        centre(ImGui::CalcTextSize(share).x);
        body_text(share, muted);
        ImGui::PopFont();
        if (go) launch(*play_edition, false);
        else if (open_pilot) show_page(Page::Pilot);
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
    sync_play_edition();
    if (play_edition) {
        const bool arcade = *play_edition == Game::Arcade;
        const auto key = terra_difficulty::key(arcade);
        const unsigned level = terra_difficulty::configured(preferences.get("game", key, ""), arcade);
        const unsigned reference = terra_difficulty::application_default(arcade);
        ImGui::TextUnformatted(arcade ? tr("Difficulty · Arcade (ST-V)", "難易度：アーケード版")
                                     : tr("Difficulty · Sega Saturn", "難易度：セガサターン版"));
        ImGui::SameLine(0, 16.f);
        ImGui::TextColored(muted, "%s", arcade ? tr("4 · Arcade default", "4：アーケードの標準")
                                               : tr("5 · Default (Arcade equivalent)", "5：標準（アーケードの標準に相当）"));
        constexpr float segment_gap = 4.f;
        const float cell = std::min(62.f, (ImGui::GetContentRegionAvail().x -
                      segment_gap * (terra_difficulty::count - 1)) / terra_difficulty::count);
        for (unsigned i = 1; i <= terra_difficulty::count; ++i) {
            if (i > 1) ImGui::SameLine(0, segment_gap);
            if (play_segment(terra_difficulty::compact_names[i-1], {cell, 38.f}, level == i, i == reference) && i != level)
                save_preference("game", key, terra_difficulty::compact_names[i-1]);
        }

        ImGui::Spacing();
        ImGui::Separator();
    }

    int language = terra_language::from_setting(preferences.get("game", "language", "japanese"));
    if (terra_menu::option_row(tr("In-game language", "ゲーム内の言語"), language, terra_language::names))
        save_preference("game", "language", terra_language::keys[language]);

    ImGui::Spacing();
    constexpr char popup[] = "###confirm-settings-reset";
    ImGui::BeginDisabled(game_process || capturing_control());
    if (button(tr("Reset settings", "設定をリセット"))) ImGui::OpenPopup(popup);
    ImGui::EndDisabled();

    const auto* viewport = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(viewport->GetWorkCenter(), ImGuiCond_Appearing, {.5f, .5f});
    ImGui::SetNextWindowSize({std::min(480.f, viewport->WorkSize.x - 32.f), 0}, ImGuiCond_Always);
    if (ImGui::BeginPopupModal(popup, nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_AlwaysAutoResize |
                                                  ImGuiWindowFlags_NoSavedSettings)) {
        body_text(tr("Reset game settings?", "ゲーム設定をリセットしますか？"));
        body_text(tr("Restores controls, graphics, sound, HUD and gameplay defaults for both editions. Applies next time you play.",
                     "両バージョンの操作・画面・音声・HUD・ゲーム設定を初期値に戻します。次の起動から反映されます。"), muted);
        body_text(tr("Game files, saves, replays, pilot and sharing settings stay as they are.",
                     "ゲームデータ、セーブ、リプレイ、パイロットと公開設定はそのままです。"), muted);
        ImGui::Spacing();
        const bool cancel = button(tr("Cancel", "キャンセル"), false, {0, 36});
        ImGui::SetItemDefaultFocus();
        ImGui::SameLine();
        ImGui::BeginDisabled(game_process != nullptr);
        const bool reset = button(tr("Reset both editions", "両方をリセット"), true, {0, 36});
        ImGui::EndDisabled();
        if (cancel || ImGui::IsKeyPressed(ImGuiKey_Escape, false) ||
            ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight, false) ||
            ImGui::IsKeyPressed(ImGuiKey_GamepadBack, false)) {
            ImGui::CloseCurrentPopup();
        } else if (reset) {
            try {
                reset_game_settings(files.home);
                preferences = Preferences(files.home / "settings.ini");
                load_choices();
                feedback = tr("Game settings restored. Your next launch uses the defaults.",
                              "設定を初期値に戻しました。次の起動から反映されます。");
                error_message.clear();
            } catch (const std::exception& e) {
                error_message = tr("Could not reset settings. ", "設定をリセットできませんでした。") + std::string(e.what());
                feedback.clear();
            }
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
    if (!feedback.empty()) body_text(feedback, accent);
    ImGui::Spacing();
    ImGui::Separator();

    auto option = [&](const char* label, const char* key, bool initial) {
        bool value = preferences.get("game", key, initial ? "true" : "false") == "true";
        if (ImGui::Checkbox(label, &value)) save_preference("game", key, value ? "true" : "false");
    };

    if (has_saturn) option("Fast Saturn loading", "saturn_fast_loading", false);
    if (has_arcade) option("Fast ST-V startup", "arcade_quick_boot", true);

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
