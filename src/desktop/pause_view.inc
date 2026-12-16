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

static std::string pause_label(MenuId id, int index) {
    switch (id) {
    case M_SCORE_BOARD: return "Online Leaderboards";
    case M_SAVE_POINT: case M_LOAD_POINT: {
        const bool save = id == M_SAVE_POINT;
        const auto& bindings = keyboard_shortcuts[save ? terra_shortcuts::Save : terra_shortcuts::Load];
        const auto key = bindings.empty() ? "Unbound" : controls::short_binding(bindings.front(), false);
        return std::string(save ? "Save (" : "Load (") + key + ")";
    }
    case M_LANGUAGE: return "Language";
    case M_AFTER_SECTION: return "After clear";
    case M_CANCEL_WAIT: return "Cancel practise";
    case M_START_RANK: return "Rank (0-255)";
    case M_BEGIN_STAGE: return "Start stage " + std::to_string(practise_options.stage) + (practise_options.boss ? " boss" : "");
    case M_HITBOXES: return "Hitboxes";
    case M_RANK_LOCATION: return "Rank position";
    case M_NEXT_EXTEND: return "Next extend";
    case M_FPS_POSITION: return "FPS";
    case M_CREDITS_POSITION: return "Credits";
    case M_P2_PROMPT: return "P2 prompt";
    case M_LOCK_ON_POINTS: return "Show Lock-On Points";
    case M_ENEMY_BASE_POINTS: return "Enemy points";
    case M_ENEMY_AWARDED_POINTS: return "Defeat points";
    case M_PICKUP_POINTS: return "Bomb points";
    case M_ENEMY_HEALTH: return "Enemy health";
    case M_SATURN_BULLETS: return "Saturn bullets";
    case M_FAST_SATURN_LOADING: return "Fast loading";
    case M_EARLY_SPRITES: return "Low input delay";
    case M_SCORING_FIXES: return "Bomb scoring";
    case M_MENU_MUSIC: return "Pause music";
    case M_MENU_VOLUME: return "Pause volume";
    case M_MUSIC_VOLUME: return "Music";
    case M_EFFECTS_VOLUME: return "Effects";
    case M_SATURN_MUSIC: return "Music mix";
    case M_OUTPUT_RESOLUTION: return "Resolution";
    case M_OUTPUT_MODE_ROW: return terra_output::label(output_mode_at(output_first+index));
    case M_WINDOW_SIZE_ROW: {
        const int entry = window_size_first+index;
        return terra_window_size::label({entry, entry ? terra_window_size::Size{} : terra_window_size::actual_size()});
    }
    case M_CRT: return "CRT filter";
    case M_RETRY: return practise::saved_point ? "Retry saved point" : "Retry stage " + std::to_string(practise::options.stage) +
        (practise::options.boss ? " boss" : "");
    case M_RESTART: return settings_page ? "Restart to apply" : "Restart";
    default: return menu_label(id);
    }
}

static std::string slot_hint(std::string value) {
    // Fit the stage, update and rank together on the single pause status line.
    const auto field = value.find("  /  Update ");
    if (field != std::string::npos) value.replace(field,12,"  F");
    const auto rank = value.find("  /  Rank ");
    if (rank != std::string::npos) value.replace(rank,10,"  Rank ");
    return value;
}

static std::string pause_hint(MenuId id) {
    switch (id) {
    case M_PRACTISE_SETUP: return "Set up an unranked stage or boss.";
    case M_RETRY: return practise::saved_point ? "Return to the loaded save." : "Restore your starting loadout.";
    case M_OPTIONS: return "Gameplay, graphics, sound and HUD.";
    case M_RESTART: return "Restart the current game.";
    case M_LOAD_POINT:
        if (terra_replay::mode == terra_replay::Mode::Record) return "Live run is being recorded.";
        return slot_filled ? slot_hint(slot_description) : "Choose a slot with a save.";
    case M_SLOT: case M_SAVE_POINT: return slot_filled ? slot_hint(slot_description) : "Empty slot";
    case M_LOAD_PREVIOUS: return slot_hint(previous_slot_description);
    case M_DIFFICULTY: return terra_difficulty::pending_level ? "Restart to apply difficulty" :
        roster::arcade ? "Default level 4" : "Level 5 matches Arcade level 4";
    case M_LANGUAGE: return "Restart to apply a new language.";
    case M_SLOWDOWN: return "Original keeps game slowdown. None removes it during play.";
    case M_SCORING_FIXES: return terra_scoring::configured(g_settings).legacy_partial ?
        "Mixed legacy settings use Original until you select Fixed." :
        "Restores bonuses, caps each at 32,000 and lifts the stock limit.";
    case M_SOUND_BUFFER: return terra_audio::buffer_help;
    case M_SATURN_MUSIC: return "Restart to hear the new mix.";
    case M_MENU_MUSIC: return "Play Saturn disc music while paused.";
    case M_SATURN_BULLETS: return "Use the Saturn artwork in Arcade.";
    case M_FAST_SATURN_LOADING: return "Shorten stage and menu loading.";
    case M_EARLY_SPRITES: return "Preview movement for faster input. Off keeps original timing.";
    case M_WINDOW_SIZE: return "Choose a preset or resize manually.";
    case M_WINDOW_SIZE_ROW: return !window_size_option_fits(window_size_first+g_menu_at) ?
        "Too large for this display." : "Choose Custom to resize by dragging.";
    case M_OUTPUT_RESOLUTION: case M_OUTPUT_MODE_ROW: return active_output_resolution != output_preference ?
        terra_output::label(output_preference) + " unavailable. Using Native." :
        "Changes render size only. Your display mode stays the same.";
    case M_RENDERER: return game_renderer_help();
    case M_PICTURE_SCALE: return "Fit the picture to your display.";
    case M_WINDOW_MODE: return "Choose windowed or full screen.";
    case M_CRT: return "Preview the filter as you switch.";
    case M_RANK: return "Shows the current in-game rank.";
    case M_RANK_UNITS: return "Percentage uses the full rank scale.";
    case M_RANK_LOCATION: return "Only free HUD positions are listed.";
    case M_NEXT_EXTEND: return extend_conflict() ? "Hidden. Move rank to free this spot." : "Score needed for an extra life.";
    case M_FPS_POSITION: return fps_conflict() ? "Hidden. Another readout uses this spot." : "Game updates per second.";
    case M_HITBOXES: return "F10 toggles hitboxes and hurtboxes.";
    case M_LOCK_ON_POINTS: return "Mark targets your web can lock on to.";
    case M_ENEMY_BASE_POINTS: return "Show each enemy's base value.";
    case M_ENEMY_AWARDED_POINTS: return "Show points where enemies fall.";
    case M_PICKUP_POINTS: return "Show points from bomb pickups.";
    case M_BOSS_HEALTH: return "Gold for the boss, blue for parts.";
    case M_ENEMY_HEALTH: return "All targets, including bosses.";
    case M_START_RANK: return "Starting difficulty from 0 to 255.";
    case M_POWER: return "Starting shot power from 0 to 5.";
    case M_BOMBS: return "Start with up to "+std::to_string(practise::max_bombs())+" bombs.";
    case M_LIVES: return "Includes your starting ship.";
    case M_AFTER_SECTION: return repeat_after_clear() ? "Restart on clear or game over." : "Play on with remaining stock.";
    case M_BEGIN_STAGE: return std::string("Launch ") + choice_name(M_SHIP,choice_at(M_SHIP)) +
        (practise_options.boss ? " at the boss." : " at the stage entrance.");
    default: return {};
    }
}

static std::string pause_action_value(MenuId id, int i) {
    switch (id) {
    case M_LOAD_POINT:
        if (terra_replay::mode == terra_replay::Mode::Record) return "Live recording";
        return slot_filled ? "" : "Empty slot";
    case M_OUTPUT_RESOLUTION: return terra_output::label(active_output_resolution);
    case M_WINDOW_SIZE: return terra_window_size::size_label(terra_window_size::actual_size());
    case M_OUTPUT_MODE_ROW: return output_first+i == output_choice() ? "Current" : "";
    case M_WINDOW_SIZE_ROW: {
        const int entry = window_size_first+i;
        if (!window_size_option_fits(entry)) return "Too large";
        if (entry != terra_window_size::preference.multiplier) return {};
        return !entry || terra_window_size::client_for({entry,{}}) == terra_window_size::actual_size() ? "Current" : "Saved";
    }
    case M_OPTIONS: case M_VIDEO: case M_SOUND: case M_GAME_OPTIONS: case M_HUD: case M_CONTROLS:
    case M_PRACTISE_SETUP: case M_SCORE_BOARD: return ">";
    default: return {};
    }
}

static void draw_menu(const native_menu::Canvas& c) {
    using namespace native_menu;
    if (pause_board_open) { terra_scores::draw_pause_board(c); return; }
    if (controls::active) { controls::draw(c); return; }
    const auto l = menu_layout();
    const auto p = l.panel;
    const bool root = !settings_page && !practise_screen;
    const auto* pad = open_pad(controls::last_pad);
    const auto accept = key(pad,SDL_GAMEPAD_BUTTON_SOUTH,"Enter");
    const auto back = key(pad,SDL_GAMEPAD_BUTTON_EAST,"Esc");
    const std::string title = practise_screen ? "PRACTISE" : settings_page == M_OPTIONS ? "OPTIONS" :
        settings_page == M_WINDOW_SIZE ? "WINDOW SIZE" : settings_page == M_OUTPUT_RESOLUTION ? "RESOLUTION" :
        settings_page == M_GAME_OPTIONS ? "GAMEPLAY" : settings_page == M_HUD ? "HUD" :
        settings_page == M_VIDEO ? "GRAPHICS" : settings_page == M_SOUND ? "SOUND" : "PAUSE";
    c.panel(p);
    const float title_end = l.restart_button.w ? l.restart_button.x : l.back_button.w ? l.back_button.x : p.x+p.w-8;
    c.text({p.x+10,p.y+3,title_end-p.x-12,19},title,Gold,Left,2);
    if (l.page_button.w) c.button(l.page_button,l.page_target ? "More" : "Top");
    if (l.back_button.w) c.button(l.back_button,"Back");
    if (l.restart_button.w) c.button(l.restart_button,key(pad,SDL_GAMEPAD_BUTTON_NORTH,"R")+" Restart",true);
    else if (root) c.text({p.x+96,p.y+4,p.w-106,18},player_state::practising ? "PRACTISE" :
            roster::arcade ? "ARCADE" : "SATURN",Dim,Right);
    c.fill(p.x+8,p.y+23,p.w-16,1,blue[5]);
    const int n = int(l.rows.size());
    if (!n) {
        c.text({p.x+8,p.y+28,p.w-16,16},"Preparing practise...",Ice,Centre);
        return;
    }
    g_menu_at = std::clamp(g_menu_at,0,n-1);
    for (int i=l.first; i<l.end; ++i) {
        const auto& row = l.rows[i];
        const auto id = row.id;
        const auto r = row.r;
        const bool focused = i == g_menu_at;
        const bool blocked = id == M_WINDOW_SIZE_ROW && !window_size_option_fits(window_size_first+i);
        const bool load_disabled = id == M_LOAD_POINT && (!slot_filled || terra_replay::mode == terra_replay::Mode::Record);
        const auto tone = load_disabled ? Disabled : focused ? Gold : blocked ? Dim : Ice;
        if (focused) {
            c.focus(r);
            c.cursor(r);
        }
        const auto a = control_area(l,row);
        const auto value = row.control == Control::Action ? pause_action_value(id,i) : std::string{};
        const float end = row.control == Control::Action ? r.x+r.w-span(value)-9 : a.x-3;
        c.text({r.x+15,r.y,end-r.x-15,r.h},pause_label(id,i),id == M_BEGIN_STAGE ? Gold : tone);
        if (row.control == Control::Action) {
            c.text({r.x,r.y,r.w-5,r.h},value,load_disabled ? Disabled : focused || value=="Current" ? Gold : Dim,Right);
        } else if (row.control == Control::Number) {
            const auto* volume = volume_control(id);
            const auto* field = practise_row(id);
            const auto number = volume ? std::to_string(g_settings.number("audio",volume->key))+"%" :
                std::to_string(field ? practise_options.*field->value : current_slot());
            const std::string cells[] = {"-10","<",number,">","+10"};
            const int count = large_range(id) ? 5 : 3;
            for (int j=0; j<count; ++j) {
                const int k = j+(count==3);
                const float center = a.x+(j+.5f)*a.w/count;
                c.text({center-16,a.y,32,a.h},cells[k],k==2 ? tone : focused ? Gold : Dim,Centre);
            }
        } else if (row.control == Control::Switch) {
            c.text({a.x,a.y,a.w-2,a.h},menu_switch_on(id) ? "On" : "Off",tone,Right);
        } else {
            std::string choice = choice_name(id,choice_at(id));
            if (id == M_PICTURE_SCALE && picture_scale == terra_picture::SquarePixelsFit) choice = "Square fit";
            c.text({a.x,a.y,10,a.h},"<",focused ? Gold : Dim,Centre);
            c.text({a.x+10,a.y,a.w-20,a.h},choice,tone,Centre);
            c.text({a.x+a.w-10,a.y,10,a.h},">",focused ? Gold : Dim,Centre);
        }
    }
    const auto& row = l.rows[g_menu_at];
    if (l.page_button.w) {
        const int track = int(l.rows[l.end-1].r.y+l.rows[l.end-1].r.h-p.y-27);
        c.fill(p.x+p.w-4,p.y+27,2,track,blue[5]);
        c.fill(p.x+p.w-4,p.y+27+track*l.offset/l.total,2,std::max(2,track*(l.end-l.first)/l.total),fire[2]);
    }
    const float footer = p.y+p.h-menu_hint_height()-15;
    c.fill(p.x+8,footer,p.w-16,1,blue[5]);
    auto hint = pause_hint(row.id);
    if (hint.empty() && practise_screen && pad) hint = "Start launches the selected stage.";
    if (!hint.empty()) c.lines({p.x+10,footer+2,p.w-20,menu_hint_height()},hint,Dim);
    std::string keys = row.control == Control::Action ? accept+" Select" : "< > Change";
    if (row.id == M_LOAD_POINT && (!slot_filled || terra_replay::mode == terra_replay::Mode::Record)) keys.clear();
    if (large_range(row.id)) keys += pad ? "   LB/RB +/-10" : "   PgUp/Dn +/-10";
    else if (settings_page == M_WINDOW_SIZE || settings_page == M_OUTPUT_RESOLUTION)
        keys += pad ? "   LB/RB Page" : "   PgUp/Dn Page";
    const auto exit = back+(root ? " Resume" : " Back");
    const float space = p.w-28-span(exit);
    if (span(keys)>space && large_range(row.id)) keys = pad ? "< >   LB/RB +/-10" : "< >   PgUp/Dn +/-10";
    c.text({p.x+10,p.y+p.h-14,space,11},keys,Ice);
    c.text({p.x+10,p.y+p.h-14,p.w-20,11},exit,Gold,Right);
}
