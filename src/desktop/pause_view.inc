#include "menu_favicon.h"
#include "pause_icons.inc"

// Coordinates are shared with menu_tap so each visible control is also a touch target.
static void menu_text(SDL_FRect box, const std::string& value, float size, SDL_FColor color,
                      bool bold = true, UiAlign align = UiAlign::Centre) {
    if (box.w <= 0 || value.empty()) return;
    const float width = ui_text_width(size, value, bold);
    if (width > box.w) size *= box.w / width;
    const float x = align == UiAlign::Left ? box.x : align == UiAlign::Right ? box.x + box.w : box.x + box.w / 2;
    ui_text(x, box.y + box.h / 2, size, value, color, bold, align);
}

static const char* presented_menu_label(MenuId id) {
    return id == M_LANGUAGE ? "In-game language" : menu_label(id);
}

static std::string menu_help(MenuId id) {
    switch (id) {
    case M_STAGE: return "Choose one of the six campaign stages.";
    case M_SECTION: return "Begin at the stage entrance or go directly to its boss.";
    case M_SHIP: return "Choose the ship you will fly for this attempt.";
    case M_SATURN_MUSIC: return "Choose the in-game music mix for this edition. Restart to apply changes.";
    case M_LANGUAGE: return "Choose the language for Arcade and Sega Saturn. Restart to apply changes.";
    case M_SCORING_FIXES: return terra_scoring::configured(g_settings).legacy_partial ?
        "Older individual settings were mixed. Using Original until you choose Fixed." :
        std::string(terra_scoring::help) + " Restart to apply.";
    case M_MENU_MUSIC: return "Play a track from the installed Saturn disc while the game is paused.";
    case M_SLOWDOWN: return "Original keeps the game's slowdown. None removes it during combat. Restart to apply.";
    case M_FAST_SATURN_LOADING: return "Shorten the wait when opening menus and loading stages.";
    case M_DIFFICULTY: return terra_difficulty::pending_level ?
        "Restart to apply. The current run keeps its difficulty." :
        (roster::arcade ? "Original game difficulty. Level 4 is the default." :
         "Level 5 is the default and matches Arcade level 4. Saturn's original Normal is level 4.");
    case M_FPS_POSITION: return fps_conflict() ?
        "Hidden: Rank or Next Extend uses this spot." : "Game updates per second, not the display refresh rate.";
    case M_NEXT_EXTEND: return extend_conflict() ?
        "Hidden: move Rank or choose another spot." : "Show the score for the next extra life. Active slots can't be shared.";
    case M_RANK_LOCATION: return "Rank and Next extend can't share a position.";
    case M_HITBOXES: return "Show hitboxes and hurtboxes. Toggle during play with F10.";
    case M_HITBOX_STYLE: return "Choose how hitboxes and hurtboxes are drawn.";
    case M_ENEMY_BASE_POINTS: return "Show each enemy’s base point value above it.";
    case M_ENEMY_AWARDED_POINTS: return "Show the points earned where you defeated an enemy.";
    case M_PICKUP_POINTS: return terra_point_display::pickup_help;
    case M_RANK: return "Show the game's changing difficulty in live play and replays.";
    case M_RANK_UNITS: return terra_rank::units_help;
    case M_RENDERER: return game_renderer_help();
    case M_RESTART_SAVE_LATER:
        return "Keep playing. The setting applies on your next game start.";
    case M_RESTART_SAVE_NOW: return "Ends the current credit or replay and restarts this edition.";
    case M_RESTART_CANCEL: return "Return without saving this change.";
    case M_WINDOW_SIZE: return "Choose a client size, or resize the window with Custom.";
    case M_OUTPUT_RESOLUTION: return "Render size only. The display or CRT signal stays unchanged.";
    case M_EARLY_SPRITES: return terra_input_delay::help;
    case M_START_RANK: return "Starting difficulty, from 0 (lowest) to 255 (highest).";
    case M_POWER: return "Starting shot power, from 0 to 5.";
    case M_BOMBS: return "Start with up to " + std::to_string(practise::max_bombs()) + " bombs.";
    case M_LIVES: return "Total ships for this attempt, including the one you fly first.";
    case M_AFTER_SECTION: return practise::repeat_section ? "Replay this section with the same loadout after each clear."
                                                           : "Carry your remaining ships and bombs into the next stage.";
    case M_BEGIN_STAGE: return "Launch " + std::string(choice_name(M_SHIP, choice_at(M_SHIP))) + " into stage " +
                                std::to_string(practise_options.stage) + (practise_options.boss ? " at the boss." : " from the start.");
    case M_RETRY: return "Restart the selected stage or boss with your starting loadout.";
    case M_CANCEL_WAIT: return "Cancel the pending practise session.";
    case M_PRACTISE_SETUP: return "Choose a stage, boss, ship and starting loadout.";
    case M_SLOT: case M_SAVE_POINT: return slot_filled ? slot_description : "This slot is empty.";
    case M_LOAD_PREVIOUS: return previous_slot_description;
    case M_LOAD_POINT: return slot_description;
    case M_RESTART: return "Restart the current edition.";
    default: return {};
    }
}

static bool menu_switch_on(MenuId id) {
    if (id == M_SATURN_BULLETS)
        return g_settings.flag("game", enhanced::setting_key(enhanced::options[id - M_BONUS_STEP], enhanced::active && !enhanced::unified_arcade));
    switch (id) {
    case M_MENU_MUSIC: return g_settings.flag("audio", "menu_music");
    case M_FAST_SATURN_LOADING: return saturn_loading::enabled;
    case M_OUBU: return roster::enabled;
    case M_EARLY_SPRITES: return input_delay_on();
    default: return false;
    }
}

static void draw_menu() {
    if (pause_board_open) return;
    if (controls::active) { controls::draw(); return; }
    using namespace pause_theme;
    const auto l = menu_layout();
    const auto& p = l.panel;
    const float u = l.u;
    if (u <= 0) return;
    auto box = [&](float x, float y, float w, float h) -> SDL_FRect {
        return {p.x + x * u, p.y + y * u, w * u, h * u};
    };
    auto fill = [&](SDL_FRect r, SDL_FColor color) {
        SDL_SetRenderDrawColorFloat(g_ren, color.r, color.g, color.b, color.a);
        SDL_RenderFillRect(g_ren, &r);
    };
    SDL_SetRenderDrawColorFloat(g_ren, .008f, .018f, .035f, .69f);
    SDL_RenderFillRect(g_ren, nullptr);
    fill({p.x - u, p.y - u, p.w + 2 * u, p.h + 2 * u}, line);
    fill(p, panel);
    const float width = p.w / u;
    fill(box(0, 0, width, 61), header);
    // A strip from the frozen game picture carries the stage artwork into the header.
    // Fade its left edge into the solid title area so text always has a clear backing.
    if (g_tex && g_tex_w && g_tex_h) {
        const auto strip = box(width - 342, 3, 342, 58);
        SDL_FRect crop{0, g_tex_h * .32f, float(g_tex_w), g_tex_h * .29f};
        SDL_RenderTexture(g_ren, g_tex, &crop, &strip);
        SDL_FColor tint = header;
        tint.a = .50f;
        const SDL_Vertex fade[] = {
            {{strip.x, strip.y}, header, {}}, {{strip.x + strip.w, strip.y}, tint, {}},
            {{strip.x + strip.w, strip.y + strip.h}, tint, {}}, {{strip.x, strip.y + strip.h}, header, {}}
        };
        constexpr int indices[] = {0, 1, 2, 0, 2, 3};
        SDL_RenderGeometry(g_ren, nullptr, fade, 4, indices, 6);
    }
    fill(box(0, 0, width, 3), ember);
    fill(box(0, 0, 128, 3), gold);
    const auto icon = box(17, 12, 38, 38);
    menu_favicon::draw(icon.x, icon.y, icon.w, [](SDL_FRect r, SDL_Color c) {
        SDL_SetRenderDrawColor(g_ren, c.r, c.g, c.b, c.a);
        SDL_RenderFillRect(g_ren, &r);
    });
    std::string edition = terra_game_title;
    if (!enhanced::active || enhanced::unified_arcade)
        edition += roster::arcade ? "   /   Arcade" : "   /   Sega Saturn";
    const float title_width = l.restart_button.w ? (l.restart_button.x - p.x) / u - 70 : width - 170;
    menu_text(box(67, 6, title_width, 18), edition, 16 * u, gold, true, UiAlign::Left);
    const std::string title = restart_choice.active() ?
                        std::string(presented_menu_label(restart_choice.setting)) + ": " +
                            choice_name(restart_choice.setting, restart_choice.value) :
                        practise_screen ? "Practice Mode" :
                        settings_page ? menu_label(*settings_page) :
                        player_state::practising ? "Practice paused" : "Paused";
    menu_text(box(66, 23, title_width, 33), title, 29 * u, ink, true, UiAlign::Left);
    const auto* pad = controls::last_pad ? open_pad(controls::last_pad) : nullptr;
    if (l.restart_button.w) {
        const char* shortcut = pad ? controls::face_name(pad, SDL_GAMEPAD_BUTTON_NORTH) : "R";
        fill(l.restart_button, gold);
        menu_text(l.restart_button, std::string(shortcut) + "   Restart to apply", 18 * u, panel);
    }
    if (l.back_button.w) {
        fill(l.back_button, field);
        menu_text(l.back_button, "‹  Back", 18 * u, ink);
    }
    for (const auto& group : l.headings) {
        const auto& r = group.rect;
        const auto* label = terra_hud_menu::label(group.section);
        const float text_width = ui_text_width(15 * u, label, true);
        menu_text(r, label, 15 * u, muted, true, UiAlign::Left);
        const float line_x = r.x + text_width + 12 * u;
        fill({line_x, r.y + r.h / 2, r.x + r.w - line_x, u}, line);
    }
    const int n = int(l.rows.size());
    if (l.first || l.end < n) {
        const float track = (l.panel.h / u - 142) * u;
        const float unit = track / n;
        fill({p.x + p.w - 8 * u, p.y + 70 * u, 3 * u, track}, field);
        fill({p.x + p.w - 8 * u, p.y + 70 * u + l.first * unit, 3 * u, (l.end - l.first) * unit}, gold);
    }
    g_menu_at = std::clamp(g_menu_at, 0, std::max(0, n - 1));
    for (int i = 0; i < n; ++i) {
        const auto& r = l.rows[i];
        if (r.r.w <= 0 || r.r.h <= 0) continue;
        const bool selected = i == g_menu_at;
        if (selected) fill({r.r.x - u, r.r.y - u, r.r.w + 2 * u, r.r.h + 2 * u}, gold);
        const bool launch = r.id == M_BEGIN_STAGE;
        fill(r.r, selected || launch ? focus : field);
        if (launch && !selected) fill({r.r.x, r.r.y, 3 * u, r.r.h}, ember);
        if (selected) fill({r.r.x, r.r.y, 5 * u, r.r.h}, gold);
        const float icon_size = 17 * u;
        pause_icons::draw(r.id, r.r.x + 14 * u, r.r.y + (r.r.h - icon_size) / 2, icon_size,
                          selected ? gold : muted);
        auto a = control_area(l, r);
        const float left = r.r.x + 43 * u;
        const float right = r.control == Control::Action ? r.r.x + r.r.w - 45 * u : a.x - 10 * u;
        const int window_entry = window_size_first + i;
        const bool window_blocked = r.id == M_WINDOW_SIZE_ROW && !window_size_option_fits(window_entry);
        const std::string name = launch ? "Launch stage " + std::to_string(practise_options.stage) +
                                          (practise_options.boss ? " boss" : "") :
                                 r.id == M_OUTPUT_MODE_ROW ? terra_output::label(output_mode_at(output_first + i))
                                 : r.id == M_WINDOW_SIZE_ROW ?
                                       terra_window_size::label({window_entry, window_entry == 0 ?
                                                                  terra_window_size::actual_size() : terra_window_size::Size{}})
                                 : presented_menu_label(r.id);
        menu_text({left, r.r.y, right - left, r.r.h}, name, 19 * u, window_blocked ? muted : ink, true, UiAlign::Left);
        if (r.control == Control::Action) {
            if (r.id == M_WINDOW_SIZE) {
                const auto value = terra_window_size::actual_size();
                menu_text({r.r.x + r.r.w - 235 * u, r.r.y, 186 * u, r.r.h},
                          terra_window_size::size_label(value), 17 * u, gold, true, UiAlign::Right);
            }
            if (r.id == M_WINDOW_SIZE_ROW) {
                std::string status;
                if (window_blocked) status = "Does not fit";
                else if (window_entry == terra_window_size::preference.multiplier)
                    status = window_entry == 0 ||
                           terra_window_size::client_for(terra_window_size::preference) == terra_window_size::actual_size() ?
                           "Current" : "Saved";
                if (!status.empty()) menu_text({r.r.x + r.r.w - 158 * u, r.r.y, 136 * u, r.r.h},
                                                status, 16 * u, window_blocked ? muted : gold, true, UiAlign::Right);
            }
            if (r.id == M_OUTPUT_RESOLUTION) {
                menu_text({r.r.x + r.r.w - 218 * u, r.r.y, 169 * u, r.r.h},
                          terra_output::label(active_output_resolution), 17 * u, gold, true, UiAlign::Right);
            }
            if (r.id == M_OUTPUT_MODE_ROW && output_first + i == output_choice())
                menu_text({r.r.x + r.r.w - 145 * u, r.r.y, 125 * u, r.r.h},
                          "Current", 16 * u, gold, true, UiAlign::Right);
            const bool sub = r.id == M_WINDOW_SIZE || r.id == M_OUTPUT_RESOLUTION || r.id == M_VIDEO || r.id == M_SOUND || r.id == M_HUD || r.id == M_CONTROLS || r.id == M_GAME_OPTIONS ||
                             r.id == M_PRACTISE_SETUP || r.id == M_SCORE_BOARD;
            if (sub || launch) menu_text({r.r.x + r.r.w - 42 * u, r.r.y, 32 * u, r.r.h}, "›", 22 * u, gold);
            continue;
        }
        fill(a, well);
        if (r.control == Control::Switch) {
            menu_text(a, menu_switch_on(r.id) ? "On" : "Off", 18 * u, ink);
        } else if (r.control == Control::Choice && value_stepper(r.id)) {
            const float cap = 28 * u;
            menu_text({a.x, a.y, cap, a.h}, "‹", 22 * u, selected ? gold : muted);
            menu_text({a.x + cap, a.y, a.w - 2 * cap, a.h}, choice_name(r.id, choice_at(r.id)), 18 * u, ink);
            menu_text({a.x + a.w - cap, a.y, cap, a.h}, "›", 22 * u, selected ? gold : muted);
        } else if (r.control == Control::Choice) {
            const int current = choice_at(r.id);
            for (int k = 0; k < choice_count(r.id); ++k) {
                auto cell = segment(l, r, k);
                cell.x += u;
                cell.w -= 2 * u;
                const bool blocked = hud_conflicting_choice(r.id, k);
                const bool active = k == current && !blocked;
                fill(cell, active ? (selected ? gold : field) : well);
                if (active && !selected)
                    fill({cell.x, cell.y + cell.h - 2 * u, cell.w, 2 * u}, muted);
                cell.x += 3 * u;
                cell.w -= 6 * u;
                menu_text(cell, choice_name(r.id, k), 16 * u, active && selected ? panel : blocked || !active ? muted : ink, active);
            }
        } else {
            const auto* field = practise_row(r.id);
            const auto* volume = volume_control(r.id);
            const auto value = volume ? std::to_string(g_settings.number("audio", volume->key)) + "%" :
                std::to_string(field ? practise_options.*field->value : current_slot());
            const std::string labels[] = {"-10", "‹", value, "›", "+10"};
            const bool wide = large_range(r.id);
            const int count = wide ? 5 : 3;
            for (int k = 0; k < count; ++k) {
                const int index = k + (wide ? 0 : 1);
                menu_text({a.x + k * a.w / count, a.y, a.w / count, a.h}, labels[index],
                          (index == 0 || index == 4 ? 16 : 20) * u, index == 2 ? ink : gold);
            }
        }
    }
    if (!n) return;
    const auto& row = l.rows[g_menu_at];
    std::string help(menu_help(row.id));
    if (settings_page == M_WINDOW_SIZE) {
        const int option = window_size_first + g_menu_at;
        help = !window_size_option_fits(option) ? "This preset does not fit the current display's work area." :
               option == 0 ? "Keep the current size. Drag the window border to resize." :
                             "Client area in window units. Does not change desktop resolution.";
        menu_text(box(430, 49, 222, 17), std::to_string(window_size_first + 1) + "-" +
                  std::to_string(window_size_first + n) + " of 11", 13 * u, muted, false, UiAlign::Right);
    }
    if (settings_page == M_OUTPUT_RESOLUTION) {
        const bool fallback = active_output_resolution != output_preference;
        help = fallback ? terra_output::label(output_preference) + " unavailable here. Using Native."
                        : "Render size only. The display or CRT signal stays unchanged.";
        if (output_count() > output_visible_rows) {
            menu_text(box(430, 49, 222, 17), std::to_string(output_first + 1) + "–" +
                      std::to_string(output_first + n) + " of " + std::to_string(output_count()),
                      13 * u, muted, false, UiAlign::Right);
        }
    }
    std::string keys = "↑↓ Move";
    if (row.control != Control::Action) keys += "     ←→ Change";
    else {
        keys += "     ";
        keys += pad ? controls::face_name(pad, SDL_GAMEPAD_BUTTON_SOUTH) : "Enter";
        keys += " Select";
    }
    if (large_range(row.id)) keys += pad ? "     LB/RB ±10" : "     PgUp/PgDn ±10";
    else if (settings_page == M_HUD || settings_page == M_WINDOW_SIZE || settings_page == M_OUTPUT_RESOLUTION)
        keys += pad ? "     LB/RB Page" : "     PgUp/PgDn Page";
    if (pad && practise_screen && !practise::preparing()) keys += "     Start to launch";
    keys += "     ";
    keys += pad ? controls::face_name(pad, SDL_GAMEPAD_BUTTON_EAST) : "Esc";
    keys += !settings_page && !practise_screen && !restart_choice.active() ? " Resume" : " Back";
    const float y = p.y + p.h - 64 * u;
    const float w = p.w - 36 * u;
    fill({p.x + 16 * u, y - 4 * u, p.w - 32 * u, u}, line);
    if (!help.empty()) menu_text({p.x + 20 * u, y, w, 27 * u}, help, 17 * u, ink, false, UiAlign::Left);
    menu_text({p.x + 20 * u, y + (help.empty() ? 0 : 25) * u, w, (help.empty() ? 52 : 31) * u},
              keys, 16 * u, muted, true, UiAlign::Left);
}
