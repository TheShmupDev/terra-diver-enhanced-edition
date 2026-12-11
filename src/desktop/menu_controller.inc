#ifdef __APPLE__
bool terra_pause_menu_open() { return g_menu_open; }
#endif

// SDL's D-pad sends edges, but a paused game still draws regularly. Route the
// first press and subsequent timed steps through the same active menu.
static void move_menu_focus(terra_menu_input::Direction step, bool repeating) {
    if (pause_board_open) terra_scores::navigate(step.x, step.y, repeating);
    else if (controls::active) controls::navigate(step.y, step.x, false, repeating);
    else on_menu_key(step.y, false, false, step.x, repeating);
}

static bool handle_menu_controller(const SDL_Event& e) {
    const bool axis = e.type == SDL_EVENT_GAMEPAD_AXIS_MOTION;
    const bool down = e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN;
    const bool up = e.type == SDL_EVENT_GAMEPAD_BUTTON_UP;
    if (!axis && !down && !up) return false;
    const auto id = axis ? e.gaxis.which : e.gbutton.which;
    const int slot = g_slots.slot_of(id);
    if (slot < 0) return false;

    terra_menu_input::Direction step{};
    int source;
    if (axis) {
        auto& axes = menu_axes[slot];
        const int index = e.gaxis.axis;
        source = SDL_GAMEPAD_BUTTON_COUNT + index;
        if (!axes.update(index, e.gaxis.value)) return false;
        const bool left = index == SDL_GAMEPAD_AXIS_LEFTX || index == SDL_GAMEPAD_AXIS_LEFTY;
        const int sign = axes.held[index];
        if (!sign) menu_repeat.release(id, source);
        if (sign) {
            controls::last_pad = id;
            pause_pointer.controller_used(e.common.timestamp);
        }
        if (!g_menu_open || !left) return false;
        const bool vertical = index == SDL_GAMEPAD_AXIS_LEFTY;
        const auto other = vertical ? SDL_GAMEPAD_AXIS_LEFTX : SDL_GAMEPAD_AXIS_LEFTY;
        const int cross = std::abs(int(SDL_GetGamepadAxis(open_pad(id)->pad, other)));
        if (!sign) {
            if (axes.navigation_axis != index) return false;
            axes.navigation_axis = -1;
            // The player may roll to the other axis without centering the whole stick.
            if (!axes.held[other] || cross < 8000) return false;
            axes.navigation_axis = other;
        } else {
            if (axes.navigation_axis >= 0 && axes.navigation_axis != index) return true;
            const int travel = std::abs(int(e.gaxis.value));
            if (axes.navigation_axis < 0 && (cross > travel || (!vertical && cross == travel))) return true;
            axes.navigation_axis = index;
        }
        const auto nav = axes.navigation_axis;
        source = SDL_GAMEPAD_BUTTON_COUNT + nav;
        step = {nav == SDL_GAMEPAD_AXIS_LEFTX ? axes.held[nav] : 0,
                nav == SDL_GAMEPAD_AXIS_LEFTY ? axes.held[nav] : 0};
    } else {
        source = e.gbutton.button;
        if (up) { menu_repeat.release(id, source); return false; }
        controls::last_pad = id;
        pause_pointer.controller_used(e.common.timestamp);
        step = terra_menu_input::dpad(e.gbutton.button);
    }

    if (!g_menu_open) return false;

    menu_repeat = {};
    if (!step) return false;
    if (controls::active && (controls::quick.active() || controls::mode == controls::Mode::Listen)) {
        if (!controls::selected() || controls::selected()->id != id) return true;
        if (!axis) return false; // Physical D-pad buttons can be assigned.
        controls::navigate(step.y, step.x, false);
        return true;
    }
    const auto page = settings_page;
    move_menu_focus(step, false);
    if (step.y || page == settings_page) menu_repeat.start(id, source, step, SDL_GetTicks());
    return true;
}
