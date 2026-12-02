#include "menu_favicon.h"

// Coordinates are shared with menu_tap so each visible control is also a touch target.
static void menu_text(SDL_FRect box, const std::string& value, float size, SDL_FColor color,
                      bool bold = true, UiAlign align = UiAlign::Centre) {
    if (box.w <= 0 || value.empty()) return;
    const float width = ui_text_width(size, value, bold);
    if (width > box.w) size *= box.w / width;
    const float x = align == UiAlign::Left ? box.x : align == UiAlign::Right ? box.x + box.w : box.x + box.w / 2;
    ui_text(x, box.y + box.h / 2, size, value, color, bold, align);
}

static std::string menu_help(MenuId id) {
    switch (id) {
    case M_STAGE: return "Choose one of the six campaign stages.";
    case M_SECTION: return "Begin at the stage entrance or go directly to its boss.";
    case M_SHIP: return "Choose the ship you will fly for this attempt.";
    case M_LOADOUT: case M_LOADOUT_DONE: {
        const auto& o = practise_options;
        return "Rank " + std::to_string(o.rank) + "   /   Shot " + std::to_string(o.power) +
               "   /   Bombs " + std::to_string(o.bombs) + "   /   Lives " + std::to_string(o.lives);
    }
    case M_START_RANK: return "Starting difficulty, from 0 (lowest) to 255 (highest).";
    case M_POWER: return "Starting shot power, from 0 to 5.";
    case M_BOMBS: return "Start with up to " + std::to_string(practise::max_bombs()) + " bombs.";
    case M_LIVES: return "Total ships for this attempt, including the one you fly first.";
    case M_AFTER_SECTION: return practise::repeat_section ? "Replay this section with the same loadout after each clear."
                                                           : "Carry your remaining ships and bombs into the next stage.";
    case M_BEGIN_STAGE: return "Launch " + std::string(choice_name(M_SHIP, choice_at(M_SHIP))) + " into stage " +
                                std::to_string(practise_options.stage) + (practise_options.boss ? " at the boss." : " from the start.");
    case M_PRACTISE: return "Use your current position and equipment as the retry point.";
    case M_RETRY: return "Restart this attempt from your practise point.";
    case M_FINISH: return "Leave practise and return to your original run.";
    case M_CANCEL_WAIT: return "Cancel the pending practise session.";
    case M_PRACTISE_SETUP: return "Choose a stage, boss, ship and starting loadout.";
    case M_SLOT: case M_SAVE_POINT: return slot_filled ? slot_description : "This slot is empty.";
    case M_LOAD_PREVIOUS: return previous_slot_description;
    case M_LOAD_POINT:
        if (slot_filled && player_state::practising) return slot_description + "  /  Load as your new retry point.";
        return slot_filled ? slot_description : "Choose an occupied slot to load a save.";
    case M_RESTART: return "Restart the current edition.";
    default: return {};
    }
}

static bool menu_switch_on(MenuId id) {
    if (id >= M_BONUS_STEP && id <= M_SATURN_BULLETS)
        return g_settings.flag("game", enhanced::options[id - M_BONUS_STEP].key);
    switch (id) {
    case M_MENU_MUSIC: return g_settings.flag("audio", "menu_music");
    case M_NO_SLOWDOWN: return terra_timing::no_slowdown;
    case M_ONLINE_RANKINGS: return g_settings.flag("online", "leaderboards");
    case M_OUBU: return roster::enabled;
    case M_PREVIEW_SPRITES: return terra_preview_sprites;
    default: return terra_early_sprites;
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
    fill(box(0, 0, 744, 77), header);
    // A strip from the frozen game picture carries the stage artwork into the header.
    // Fade its left edge into the solid title area so text always has a clear backing.
    if (g_tex && g_tex_w && g_tex_h) {
        const auto strip = box(402, 3, 342, 74);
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
    fill(box(0, 0, 744, 3), ember);
    fill(box(0, 0, 128, 3), gold);
    const auto icon = box(21, 19, 48, 48);
    menu_favicon::draw(icon.x, icon.y, icon.w, [](SDL_FRect r, SDL_Color c) {
        SDL_SetRenderDrawColor(g_ren, c.r, c.g, c.b, c.a);
        SDL_RenderFillRect(g_ren, &r);
    });
    std::string edition = terra_game_title;
    if (!enhanced::active) edition += roster::arcade ? "   /   ST-V Arcade" : "   /   Sega Saturn";
    const float title_width = l.restart_button.w ? (l.restart_button.x - p.x) / u - 92 : 510;
    menu_text(box(82, 10, title_width, 22), edition, 16 * u, gold, true, UiAlign::Left);
    const char* title = practise_loadout ? "Starting loadout" : practise_screen ? "Practise setup" :
                        options_page ? menu_label(*options_page) : g_video_options ? "Picture" :
                        player_state::practising ? "Practise paused" : "Pause menu";
    menu_text(box(80, 29, title_width, 41), title, 39 * u, ink, true, UiAlign::Left);
    const auto* pad = controls::last_pad ? open_pad(controls::last_pad) : nullptr;
    if (l.restart_button.w) {
        const char* shortcut = pad ? controls::face_name(pad, SDL_GAMEPAD_BUTTON_NORTH) : "R";
        fill(l.restart_button, gold);
        menu_text(l.restart_button, std::string(shortcut) + "   Restart to apply", 21 * u, panel);
    }
    if (l.back_button.w) {
        fill(l.back_button, field);
        menu_text(l.back_button, "‹  Back", 21 * u, ink);
    }
    const int n = int(l.rows.size());
    g_menu_at = std::clamp(g_menu_at, 0, std::max(0, n - 1));
    for (int i = l.first; i < std::min(n, l.first + menu_page_size); ++i) {
        const auto& r = l.rows[i];
        const bool selected = i == g_menu_at;
        if (selected) fill({r.r.x - u, r.r.y - u, r.r.w + 2 * u, r.r.h + 2 * u}, gold);
        const bool launch = r.id == M_BEGIN_STAGE;
        fill(r.r, selected || launch ? focus : field);
        if (launch && !selected) fill({r.r.x, r.r.y, 3 * u, r.r.h}, ember);
        if (selected) {
            fill({r.r.x, r.r.y, 5 * u, r.r.h}, gold);
            menu_text({r.r.x + 8 * u, r.r.y, 20 * u, r.r.h}, "›", 32 * u, gold);
        }
        auto a = control_area(l, r);
        const float left = r.r.x + 33 * u;
        const float right = r.control == Control::Action ? r.r.x + r.r.w - 45 * u : a.x - 10 * u;
        const std::string name = launch ? "Launch stage " + std::to_string(practise_options.stage) +
                                          (practise_options.boss ? " boss" : "") : menu_label(r.id);
        menu_text({left, r.r.y, right - left, r.r.h}, name, 25 * u,
                  r.id == M_LOAD_POINT && !slot_filled ? muted : ink, true, UiAlign::Left);
        if (r.control == Control::Action) {
            const bool sub = r.id == M_VIDEO || r.id == M_CONTROLS || r.id == M_EXPERIMENTAL || r.id == M_BUG_FIXES ||
                             r.id == M_PRACTISE_SETUP || r.id == M_LOADOUT || r.id == M_SAVES;
            if (r.id == M_LOADOUT) {
                auto summary = a;
                summary.x -= 73 * u;
                summary.w += 32 * u;
                menu_text(summary, menu_help(M_LOADOUT), 17 * u, muted, false, UiAlign::Right);
            }
            if (sub || launch) menu_text({r.r.x + r.r.w - 42 * u, r.r.y, 32 * u, r.r.h}, "›", 31 * u, gold);
            continue;
        }
        fill(a, well);
        if (r.control == Control::Switch) {
            menu_text(a, menu_switch_on(r.id) ? "On" : "Off", 22 * u, ink);
        } else if (r.control == Control::Choice) {
            ui_text(a.x + 15 * u, a.y + a.h / 2, 27 * u, "‹", gold, true);
            ui_text(a.x + a.w - 15 * u, a.y + a.h / 2, 27 * u, "›", gold, true);
            menu_text({a.x + 32 * u, a.y, a.w - 64 * u, a.h}, choice_name(r.id, choice_at(r.id)), 24 * u, ink);
        } else {
            const auto* field = practise_row(r.id);
            const auto value = std::to_string(field ? practise_options.*field->value : current_slot());
            const std::string labels[] = {"-10", "‹", value, "›", "+10"};
            const bool wide = large_range(r.id);
            const int count = wide ? 5 : 3;
            for (int k = 0; k < count; ++k) {
                const int index = k + (wide ? 0 : 1);
                menu_text({a.x + k * a.w / count, a.y, a.w / count, a.h}, labels[index],
                          (index == 0 || index == 4 ? 19 : 26) * u, index == 2 ? ink : gold);
            }
        }
    }
    if (!n) return;
    const auto& row = l.rows[g_menu_at];
    const auto help = row.id == M_LOADOUT ? "Set the starting difficulty, weapon strength and supplies." : menu_help(row.id);
    std::string keys = pad ? "D-pad / stick  ↑↓" : "↑↓ Move";
    if (row.control != Control::Action) keys += "     ←→ Change";
    else {
        keys += "     ";
        keys += pad ? controls::face_name(pad, SDL_GAMEPAD_BUTTON_SOUTH) : "Enter";
        keys += " Select";
    }
    if (large_range(row.id)) keys += pad ? "     Shoulders +/-10" : "     PgUp/PgDn +/-10";
    if (pad && practise_screen && !practise::preparing()) keys += "     Start to launch";
    keys += "     ";
    keys += pad ? controls::face_name(pad, SDL_GAMEPAD_BUTTON_EAST) : "Esc";
    keys += " Back";
    const float y = p.y + p.h - 64 * u;
    const float w = p.w - (l.next.w ? 180 : 36) * u;
    if (!help.empty()) menu_text({p.x + 20 * u, y, w, 27 * u}, help, 19 * u, ink, false, UiAlign::Left);
    menu_text({p.x + 20 * u, y + (help.empty() ? 0 : 25) * u, w, (help.empty() ? 56 : 31) * u},
              keys, 19 * u, muted, true, UiAlign::Left);
    if (l.next.w) {
        fill(l.previous, field);
        fill(l.next, field);
        menu_text(l.previous, "‹", 28 * u, gold);
        menu_text(l.next, "›", 28 * u, gold);
        const auto page = std::to_string(1 + l.first / menu_page_size) + "/" + std::to_string((n + menu_page_size - 1) / menu_page_size);
        menu_text({l.previous.x + l.previous.w, l.previous.y, l.next.x - l.previous.x - l.previous.w, l.previous.h}, page, 19 * u, ink);
    }
}
