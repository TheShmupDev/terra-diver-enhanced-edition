#include "settings_reset.h"
#include "wizard.h"
#include "../src/audio_buffer.h"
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
#include "launcher_menu_style.h"
#include "../src/desktop/launcher_menu.h"
#include "../src/desktop/window_size_sdl.h"

namespace setup {
// Keep values in a single column, including when the window is narrow.
static void setting_label(const char *name) {
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(name);
    ImGui::SameLine(std::max(164.f, ImGui::CalcTextSize(name).x + ImGui::GetStyle().ItemSpacing.x));
    ImGui::SetNextItemWidth(-1);
}

void Wizard::graphics_page() {
    ImGui::SeparatorText(tr("Display", "画面"));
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
    ImGui::SeparatorText(tr("Rendering", "描画"));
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
    using terra_hud::Item;
    using terra_hud::Position;
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, {ImGui::GetStyle().FramePadding.x, 4.f});
    const auto* conflict = tr("Another HUD item uses this position.", "別のHUD表示がこの位置を使用中です。");
    const auto layout = [&] {
        return terra_hud::Layout{credits_position,
            terra_hud::rank_position(terra_rank::Display(rank),terra_rank::Location(rank_location)),
            next_extend_position,fps_position,player2_prompt_position,false};
    };
    const char* all_positions[] = {tr("Off","オフ"),tr("Top centre","上中央"),
        tr("Bottom left","左下"),tr("Bottom right","右下"),tr("Bottom centre","下中央"),tr("Top right","右上")};
    auto position_picker = [&](const char* id, const char* label, int& value, const auto& names,
                               const bool* usable, const char* help) {
        setting_label(label);
        item_tooltip(help);
        ImGui::SetNextItemWidth(std::min(280.f, ImGui::GetContentRegionAvail().x));
        const char* preview = value < 0 ? tr("Hidden · position in use", "非表示（位置が使用中）") : names[value];
        if (!combo_with_tooltip(id, preview, help)) return false;
        bool changed = false;
        for (int i = 0; i < int(std::size(names)); ++i) {
            ImGui::BeginDisabled(!usable[i]);
            if (ImGui::Selectable(names[i], i == value) && i != value) {
                value = i;
                changed = true;
            }
            if (i == value && usable[i]) ImGui::SetItemDefaultFocus();
            if (!usable[i]) item_tooltip(conflict, true, ImGuiHoveredFlags_AllowWhenDisabled);
            ImGui::EndDisabled();
        }
        ImGui::EndCombo();
        return changed;
    };
    auto position_row = [&](const char* id, const char* label, Item item, Position& position, const char* help) {
        bool usable[terra_extend::position_count]{};
        for (int i=0; i<terra_extend::position_count; ++i)
            usable[i] = !layout().blocked(item,Position(i));
        const bool hidden = !usable[int(position)];
        int value = hidden ? -1 : int(position);
        if (position_picker(id, label, value, all_positions, usable, help)) {
            position = Position(value);
            return true;
        }
        return false;
    };

    ImGui::SeparatorText(tr("Rank", "ランク"));
    ImGui::PushID("rank-section");
    const auto rank_display = terra_rank::Display(rank);
    const auto rank_position = terra_rank::Location(rank_location);
    const bool display_blocked = layout().blocked(Item::Rank,terra_hud::rank_position(terra_rank::Display::Number,rank_position));
    const bool can_display[] = {true,
        !display_blocked || rank_display == terra_rank::Display::Number,
        !display_blocked || rank_display == terra_rank::Display::Graph,
        !display_blocked || rank_display == terra_rank::Display::Both};
    const char* displays[] = {tr("Off","オフ"),tr("Number","数値"),tr("Graph","グラフ"),tr("Both","両方")};
    if (terra_menu::option_row(tr("Display","表示"),rank,displays,
        tr("Shows Rank as a number, a graph, or both.","ランクを数値、グラフ、または両方で表示します。"),
        can_display,conflict)) refresh_next_extend_choice();
    const char* units[] = {tr("Absolute","実数"),tr("Percentage","割合")};
    terra_menu::option_row(tr("Units","単位"),rank_units,units,
        tr("Absolute shows 0–255. Percentage scales it to 0–100. The game's difficulty is unchanged.",
           "実数は0〜255、割合は0〜100で表示します。難易度は変わりません。"));
    ImGui::PopID();

    ImGui::SeparatorText(tr("HUD positions", "HUDの位置"));
    const char* positions[] = {tr("Bottom left","左下"),tr("Bottom right","右下"),
        tr("Top centre","上中央"),tr("Bottom centre","下中央"),tr("Top right","右上")};
    bool rank_usable[std::size(positions)]{};
    for (int i = 0; i < int(std::size(positions)); ++i)
        rank_usable[i] = !layout().blocked(Item::Rank,terra_hud::rank_position(
            terra_rank::Display::Number,terra_rank::Location(i)));
    if (position_picker("##rank-position", tr("Rank","ランク"), rank_location, positions, rank_usable,
        tr("Place Rank inside the game picture.","ゲーム画面の中でランクの位置を選びます。")))
        refresh_next_extend_choice();
    if (position_row("##extend-position", tr("Next Extend","次のエクステンド"), Item::Extend, next_extend_position,
        tr("Shows the score needed for the next extra life. Off hides it.",
           "次のエクステンドに必要な得点を表示します。オフで非表示にします。"))) next_extend_edited = true;
    position_row("##fps-position", tr("FPS counter","FPS表示"), Item::Fps, fps_position,
        tr("Game updates per second, not the display refresh rate.","ゲーム内の毎秒の更新回数を表示します。"));
    position_row("##credits-position", tr("Credits","クレジット"), Item::Credits, credits_position,
        tr("Move or hide the original credit count.","クレジット表示を移動・非表示にします。"));
    const char* prompt_positions[] = {tr("Top right","右上"),tr("Off","オフ")};
    const bool prompt_usable[] = {!layout().prompt_blocked(),true};
    int prompt = player2_prompt_position == Position::Off;
    if (position_picker("##p2-position", tr("Player 2 prompt","2Pの案内"), prompt, prompt_positions, prompt_usable,
        tr("Set the flashing Player 2 prompt. This does not change joining or scores.",
           "2Pの案内表示です。参加やスコアには影響しません。")))
        player2_prompt_position = prompt ? Position::Off : Position::TopRight;

    ImGui::Spacing();
    ImGui::SeparatorText(tr("Gameplay overlays", "プレイ中の表示"));
    auto overlay = [&](const char* label, const char* key, const char* help) {
        bool enabled = preferences.get("display", key, "false") == "true";
        if (ImGui::Checkbox(label, &enabled)) save_preference("display", key, enabled ? "true" : "false");
        item_tooltip(help);
    };
    overlay(tr("Show hitboxes", "当たり判定を表示"), "hitboxes",
            tr("Show attack and damage areas. F10 switches this on or off during play.",
               "攻撃やダメージの当たり判定を表示します。プレイ中はF10で切り替えます。"));
    if (preferences.get("display", "hitboxes", "false") == "true") {
        const char* style_names[] = {tr(terra_hitboxes::style_names[0], "細い線"), tr(terra_hitboxes::style_names[1], "太い線"),
                                     tr(terra_hitboxes::style_names[2], "塗りつぶし")};
        int style = static_cast<int>(terra_hitboxes::style_from_setting(preferences.get("display", terra_hitboxes::style_key, "")));
        if (terra_menu::option_row(tr("Style", "表示方法"), style, style_names,
                                   tr("Choose thin lines, thick outlines, or translucent fill.",
                                      "細い線、太い線、半透明の塗りつぶしから選べます。")))
            save_preference("display", terra_hitboxes::style_key, terra_hitboxes::style_values[style]);
    }
    using namespace terra_point_display;
    overlay(tr(lock_points_label, "ロックオンポイントを表示"), lock_points_key,
            tr("Mark targets your web can lock on to.", "ウェブでロックオンできる対象に印を表示します。"));
    overlay(tr(base_label, "敵の基本点"), base_key,
            tr("Show the enemy’s base point value above it during play.", "プレイ中に敵の上へ基本点を表示します。"));
    overlay(tr(awarded_label, "撃破時の獲得点"), awarded_key,
            tr("Show the points you earned where you defeated an enemy.", "敵を倒した場所に獲得点を表示します。"));
    overlay(tr(pickup_label, pickup_label_ja), pickup_key, tr(pickup_help, pickup_help_ja));
    overlay(tr(health_label, "ボスの体力"), health_key,
            tr("Gold bars marked BOSS show the main health. Short blue bars show each part’s health.",
               "金色のBOSSゲージは本体の体力、短い青色のゲージは各部位の体力を示します。"));
    overlay(tr(enemy_health_label, "敵の体力ゲージを表示"), enemy_health_key,
            tr("Show health for everything you can damage, including bosses and their parts.",
               "ボス本体や各部位を含め、ダメージを与えられるすべての対象に体力ゲージを表示します。"));
    ImGui::PopStyleVar();
}

void Wizard::sound_page() {
    ImGui::SeparatorText(tr("Volume", "音量"));
    setting_label(terra_audio::master.label);
    const auto* test = tr("Test sound", "音をテスト");
    const float button_width = ImGui::CalcTextSize(test).x + 2 * ImGui::GetStyle().FramePadding.x;
    ImGui::SetNextItemWidth(-button_width - ImGui::GetStyle().ItemSpacing.x);
    ImGui::SliderInt("##volume", &volume, 0, 100, "%d%%");
    ImGui::SameLine();
    if (button(test, false, {button_width, 0})) test_audio();
    for (int i = 0; i < terra_audio::Count; ++i) {
        const auto& control = terra_audio::controls[i];
        setting_label(control.label);
        ImGui::PushID(control.key);
        ImGui::SliderInt("##level", &channel_volume[i], 0, 100, "%d%%");
        ImGui::PopID();
    }
    int buffering = terra_audio::buffer_index(preferences.get("audio", terra_audio::buffer_key, "normal"));
    if (terra_menu::option_row(tr(terra_audio::buffer_label, "音声バッファ"), buffering,
                               launcher_japanese ? terra_audio::buffer_names_ja : terra_audio::buffer_names))
        save_preference("audio", terra_audio::buffer_key, terra_audio::buffers[buffering].value);
    body_text(tr(terra_audio::buffer_help,
                 "音が割れたり途切れたりする場合は「高」を選びます。効果音が少し遅れることがあります。"), muted);
    ImGui::SeparatorText(tr("Music", "音楽"));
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

// Mark the reference difficulty separately from the current selection.
static bool play_segment(const char* label, ImVec2 size, bool selected, bool reference = false) {
    if (selected) ImGui::PushStyleColor(ImGuiCol_Button, menu::color(menu::blue[5]));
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

    const menu::Art art{*this};
    const auto available = ImGui::GetContentRegionAvail();
    const bool compact = available.y < 300;
    // With two tab rows at minimum size, leave the recording choice in view.
    const bool tight = available.y < 210;
    if (tight) ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {ImGui::GetStyle().ItemSpacing.x, 4.f});
    const float gap = ImGui::GetStyle().ItemSpacing.x;
    const float half = std::floor((available.x - gap) * .5f);
    const float row = tight ? 30.f : compact ? 36.f : std::clamp(available.y * .14f, 42.f, 62.f);
    const float play_height = tight ? 36.f : compact ? 46.f : std::clamp(available.y * .21f, 60.f, 90.f);
    const float room = available.y - 2*row - play_height - 2*ImGui::GetTextLineHeight() -
                       ImGui::GetFrameHeightWithSpacing() - 4*ImGui::GetStyle().ItemSpacing.y;
    const float space = std::clamp(std::floor(room / 4), 0.f, 45.f);
    auto pad = [&] { ImGui::SetCursorPosY(ImGui::GetCursorPosY()+space); };
    if (!compact) {
        pad();
        art.heading(tr("Select edition", "バージョンを選択"), 2, false);
    }
    auto edition_button = [&](Game edition, const char* label) {
        if (art.button(label, {half, row}, *play_edition == edition)) {
            play_edition = edition;
            play_edition_chosen = true;
        }
    };
    edition_button(Game::Arcade, tr("Arcade (ST-V)", "アーケード版（ST-V）"));
    ImGui::SameLine();
    edition_button(Game::Saturn, tr("Sega Saturn", "セガサターン版"));

    const bool arcade = *play_edition == Game::Arcade;
    const bool installed = arcade ? has_arcade : has_saturn;
    pad();
    // Put both rule choices on one line so Play and recording still fit at minimum height.
    const ImVec2 choice{std::floor((half - gap) * .5f), row};
    auto rule = [&](const char* key, const char* heading, const char* original, const char* alternate, bool enabled) {
        ImGui::PushID(key);
        ImGui::BeginGroup();
        art.heading(heading, 2, false);
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, {ImGui::GetStyle().FramePadding.x, 0.f});
        if (art.button(original, choice, !enabled) && enabled) save_preference("game", key, "false");
        ImGui::SameLine();
        if (art.button(alternate, choice, enabled) && !enabled) save_preference("game", key, "true");
        ImGui::PopStyleVar();
        ImGui::EndGroup();
        ImGui::PopID();
    };
    const auto scoring = terra_scoring::from_settings(preferences.get("game", terra_scoring::key, ""),
        preferences.get("game", "enhanced_bonus_step", ""), preferences.get("game", "enhanced_bonus_cap", ""),
        preferences.get("game", "enhanced_bomb_stock", ""));
    rule(terra_scoring::key, tr(terra_scoring::label, terra_scoring::label_ja),
         tr("Original", "オリジナル"), tr("Fixed", "修正版"), scoring.fixed);
    bomb_scoring_tooltip(launcher_japanese, scoring.legacy_partial ?
        tr("Older individual settings were mixed, so Original is active. Choose Fixed to enable all three.",
           "以前の個別設定が混在しているため、オリジナルを使用します。すべて有効にするには修正版を選んでください。") : nullptr);

    ImGui::SameLine();
    const bool no_slowdown = terra_speed_setting::from_settings(
        preferences.get("game", terra_speed_setting::key, ""), preferences.get("game", "no_slowdown", ""),
        preferences.get("game", "enhanced_no_slowdown", ""));
    const auto& speeds = launcher_japanese ? terra_speed_setting::names_ja : terra_speed_setting::names;
    rule(terra_speed_setting::key, tr(terra_speed_setting::label, terra_speed_setting::label_ja),
         speeds[0], speeds[1], no_slowdown);
    item_tooltip(tr(terra_speed_setting::help, terra_speed_setting::help_ja));

    pad();
    if (installed) {
        const bool go = art.button(
            arcade ? tr("Play (Arcade)", "プレイ（アーケード版）")
                   : tr("Play (Saturn)", "プレイ（サターン版）"), {-1, play_height}, true, compact ? 3 : 4, true);
        if (go) launch(*play_edition, false);

        const char* label = tr("Record replay", "リプレイを記録");
        const char* on = tr("On", "オン");
        const char* off = tr("Off", "オフ");
        const float state_width = std::max(ImGui::CalcTextSize(on).x, ImGui::CalcTextSize(off).x);
        const float button_width = 30.f + ImGui::CalcTextSize(label).x + 16.f + state_width + 12.f;
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, {30.f, tight ? 4.f : 6.f});
        ImGui::PushStyleVar(ImGuiStyleVar_ButtonTextAlign, {0.f, .5f});
        if (ImGui::Button(label, {button_width, 0}))
            save_preference("replays", "record_run", record_run() ? "false" : "true");
        ImGui::PopStyleVar(2);
        const bool recording = record_run();
        const auto a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
        auto* draw = ImGui::GetWindowDrawList();
        const ImVec2 centre{a.x + 15.f, (a.y + b.y) * .5f};
        const auto red = ImGui::GetColorU32(ImVec4(1.f, .24f, .26f, 1.f));
        if (recording) draw->AddCircleFilled(centre, 6.f, red, 20);
        else draw->AddCircle(centre, 6.f, red, 20, 2.f);
        draw->AddText({b.x - state_width - 12.f, centre.y - ImGui::GetTextLineHeight() * .5f},
                      ImGui::GetColorU32(recording ? accent : muted), recording ? on : off);
        ImGui::SameLine();
        ImGui::PushFont(nullptr, 16.f);
        const auto* required = tr("Required for replay uploads.", "リプレイの送信には記録が必要です。");
        const auto* status = !recording ? tr("Load state available. No score submission.", "ロード可。スコア送信なし。") :
            sharing_scores() ? tr("Sharing on. Load state disabled.", "公開オン。ロード不可。") :
                               tr("Local only. Load state disabled.", "ローカル保存。ロード不可。");
        const auto width = ImGui::GetContentRegionAvail().x;
        ImGui::TextColored(muted, "%s", required);
        if (ImGui::CalcTextSize(required).x + gap + ImGui::CalcTextSize(status).x <= width) {
            ImGui::SameLine();
            ImGui::TextColored(muted, "%s", status);
        } else {
            item_tooltip(status);
        }
        ImGui::PopFont();
    } else {
        body_text(arcade ? tr("Arcade files haven't been added yet.", "アーケード版のデータは未登録です。")
                         : tr("Saturn files haven't been added yet.", "サターン版のデータは未登録です。"), muted);
        if (button(arcade ? tr("Set up Arcade", "アーケード版を準備") : tr("Set up Sega Saturn", "セガサターン版を準備"),
                   false, {-1, compact ? 40.f : 46.f})) {
            show_page(Page::Files);
            focus_file_edition = play_edition;
        }
    }
    if (tight) ImGui::PopStyleVar();
}

void Wizard::practise_page() {
    if (!play_edition || !(*play_edition == Game::Arcade ? has_arcade : has_saturn)) {
        body_text(tr("Choose an installed edition above or add game files.", "上でバージョンを選択するか、データを追加してください。"));
        if (button(tr("Add game files", "ゲームデータを追加"))) {
            focus_file_edition = play_edition;
            show_page(Page::Files);
        }
        return;
    }
    auto& o = practise_setup;
    const menu::Art art{*this};
    const auto room = ImGui::GetContentRegionAvail();
    const bool compact = room.y < 340.f;
    const float gap = compact ? 3.f : 8.f;
    const float label_width = room.x < 600 ? 116.f : 146.f;
    const float row = compact ? std::clamp(std::floor((room.y - 52.f) / 6), 22.f, 32.f) :
                                std::clamp((room.y - 128.f) / 6, 34.f, 46.f);
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {gap, gap});
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, {5.f, (row - ImGui::GetTextLineHeight()) * .5f});
    auto choices = [&](const char* label, const char* const* names, int count, int current) {
        ImGui::PushID(label);
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(label);
        const float width = std::floor((room.x - label_width - gap * (count - 1)) / count);
        for (int i = 0; i < count; ++i) {
            ImGui::SameLine(i ? 0.f : label_width);
            if (art.button(names[i], {width, row}, i == current)) current = i;
        }
        ImGui::PopID();
        return current;
    };
    const char* stages[] = {"1", "2", "3", "4", "5", "6"};
    const char* sections[] = {tr("Stage start", "ステージ開始"), tr("Boss", "ボス")};
    const char* after[] = {tr("Repeat", "くり返す"), tr("Continue", "続ける")};
    const int stage = 1 + choices(tr("Stage", "ステージ"), stages, 6, o.stage - 1);
    const bool boss = choices(tr("Start at", "開始位置"), sections, 2, o.boss);
    o.select_start(stage, boss);
    o.ship = 1 + choices(tr("Ship", "機体"), practise::ships, practise_ship_count(), o.ship - 1);
    const float middle_gap = compact ? 12.f : 24.f;
    const float half = std::floor((room.x - middle_gap) / 2);
    auto number = [&](const char* label, int& value, int low, int high, bool right) {
        const float start = right ? half + middle_gap : 0.f;
        if (right) ImGui::SameLine(start);
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(label);
        ImGui::SameLine(start + label_width);
        ImGui::SetNextItemWidth(half - label_width - 40.f);
        ImGui::PushID(label);
        ImGui::SliderInt("##value", &value, low, high, "", ImGuiSliderFlags_AlwaysClamp);
        ImGui::SameLine(start + half - 34.f);
        ImGui::Text("%d", value);
        ImGui::PopID();
    };
    number(tr("Rank (0-255)", "ランク (0-255)"), o.rank, 0, 255, false);
    number(tr("Shot power", "ショット"), o.power, 0, 5, true);
    number(tr("Lives", "残機"), o.lives, 1, 10, false);
    number(tr("Bombs", "ボム"), o.bombs, 0, practise_bomb_limit(), true);
    o.repeat = choices(tr("After clear", "クリア後"), after, 2, !o.repeat) == 0;
    ImGui::PopStyleVar();
    ImGui::PushFont(nullptr, 16.f);
    if (compact) {
        ImGui::PushTextWrapPos(room.x - 190.f);
        ImGui::TextColored(muted, "%s", o.repeat ? tr("Unranked. Restart on clear or game over.", "ランキング対象外。同じ設定で再開。")
                                                 : tr("Unranked. Keep lives and bombs.", "ランキング対象外。残機とボムを引き継ぎます。"));
        ImGui::PopTextWrapPos();
        ImGui::SameLine(room.x - 180.f);
    } else {
        body_text(o.repeat ? tr("Unranked. Restart with this setup after a clear or game over.",
                                "ランキング対象外。クリア時とゲームオーバー時に同じ設定で再開します。")
                           : tr("Unranked. Keep your remaining lives and bombs as you play on.",
                                "ランキング対象外。残機とボムを引き継いで続けます。"), muted);
    }
    ImGui::PopFont();
    ImGui::BeginDisabled(game_process || !pending_watch_id.empty() || replay_transfer.valid());
    if (art.button(tr("Start practise", "練習開始"), {-1, compact ? 32.f : 56.f}, true, compact ? 2 : 3, true))
        launch(*play_edition, false);
    ImGui::EndDisabled();
    ImGui::PopStyleVar();
}

void Wizard::game_settings_page() {
    if (play_edition) {
        const bool arcade = *play_edition == Game::Arcade;
        constexpr float segment_gap = 4.f;
        const auto key = terra_difficulty::key(arcade);
        const unsigned level = terra_difficulty::configured(preferences.get("game", key, ""), arcade);
        const unsigned reference = terra_difficulty::application_default(arcade);
        ImGui::TextUnformatted(arcade ? tr("Difficulty · Arcade (ST-V)", "難易度：アーケード版")
                                     : tr("Difficulty · Sega Saturn", "難易度：セガサターン版"));
        ImGui::SameLine(0, 16.f);
        ImGui::TextColored(muted, "%s", arcade ? tr("4 · Arcade default", "4：アーケードの標準")
                                               : tr("5 · Default (Arcade equivalent)", "5：標準（アーケードの標準に相当）"));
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
    ImGui::Separator();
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
