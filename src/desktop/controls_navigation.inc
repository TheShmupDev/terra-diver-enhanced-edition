static void cycle_device(int step) {
    if (g_pads.size() < 2) return;
    const auto at = selected() - g_pads.data();
    const int n = int(g_pads.size());
    device = g_pads[(int(at) + step + n) % n].id;
    notice.clear();
}

static void activate() {
    if (mode == Mode::Swap) {
        assign();
        return;
    }
    if (mode == Mode::Reset) {
        Settings next = g_settings, defaults;
        const auto profile = section(controller);
        for (const auto& action : actions)
            next.set(profile, action.key, defaults.get(controller ? "gamepad" : "keyboard", action.key));
        store(std::move(next));
        return;
    }
    if (selected_row < 0) {
        cycle_device(1);
        return;
    }
    const auto* p = selected();
    if (controller && !p) {
        notice = "Connect a controller to change its buttons.";
        return;
    }
    notice.clear();
    if (selected_row == count) {
        mode = Mode::Reset;
        confirm_change = false;
        return;
    }
    if (controller) {
        device = p->id;
        trigger_ready[0] = SDL_GetGamepadAxis(p->pad, SDL_GAMEPAD_AXIS_LEFT_TRIGGER) < 8000;
        trigger_ready[1] = SDL_GetGamepadAxis(p->pad, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) < 8000;
    }
    mode = Mode::Listen;
}

static void back() {
    if (mode == Mode::Browse)
        active = false;
    else {
        mode = Mode::Browse;
        notice.clear();
    }
}

struct Layout {
    float u = std::min({display_scale(), 0.96f * g_out_w / 680.f, 0.96f * g_out_h / 606.f});
    SDL_FRect panel{(g_out_w - 680 * u) / 2, (g_out_h - 606 * u) / 2, 680 * u, 606 * u};
    SDL_FRect box(float x, float y, float w, float h) const {
        return {panel.x + x * u, panel.y + y * u, w * u, h * u};
    }
    SDL_FRect cell(int i, bool pad) const { return box(pad ? 442 : 224, 91 + 32 * i, 216, 30); }
    SDL_FRect reset(bool pad) const { return box(pad ? 442 : 224, 517, 216, 34); }
    SDL_FRect back_button() const { return box(578, 12, 80, 33); }
    SDL_FRect device_button() const { return box(442, 52, 216, 32); }
    SDL_FRect confirm(bool yes) const { return box(yes ? 346 : 140, 321, 194, 38); }
};

static bool hits(SDL_FRect r, float x, float y) {
    SDL_FPoint point{x, y};
    return SDL_PointInRectFloat(&point, &r);
}

static void click(float x, float y) {
    Layout layout;
    if (mode == Mode::Swap || mode == Mode::Reset) {
        if (hits(layout.confirm(true), x, y))
            activate();
        else if (hits(layout.confirm(false), x, y))
            back();
        return;
    }
    if (hits(layout.back_button(), x, y)) {
        back();
        return;
    }
    if (mode == Mode::Listen) return;
    if (hits(layout.device_button(), x, y) && g_pads.size() > 1) {
        selected_row = -1;
        cycle_device(1);
        return;
    }
    for (int i = 0; i <= count; ++i)
        for (bool pad : {false, true})
            if (hits(i == count ? layout.reset(pad) : layout.cell(i, pad), x, y)) {
                selected_row = i;
                controller = pad;
                activate();
                return;
            }
}

static void navigate(int dy, int dx, bool ok) {
    if (mode == Mode::Swap || mode == Mode::Reset) {
        if (dx) confirm_change = dx > 0;
        if (ok) {
            if (confirm_change)
                activate();
            else
                back();
        }
        return;
    }
    if (ok) {
        activate();
        return;
    }
    if (mode != Mode::Browse) return;
    if (dx && selected_row < 0)
        cycle_device(dx);
    else if (dx)
        controller = dx > 0 && selected();
    if (dy) {
        int first = g_pads.size() > 1 ? -1 : 0;
        if (selected_row < first) selected_row = 0;
        selected_row += dy;
        if (selected_row < first) selected_row = count;
        if (selected_row > count) selected_row = first;
    }
    if (dx || dy) notice.clear();
}

static bool event(const SDL_Event& e) {
    if (e.type == SDL_EVENT_GAMEPAD_REMOVED && e.gdevice.which == device) {
        mode = Mode::Browse;
        device = 0;
        controller = false;
        notice = "Controller disconnected.";
        return false;
    }
    if (e.type == SDL_EVENT_WINDOW_FOCUS_LOST) {
        mode = Mode::Browse;
        notice.clear();
        return false;
    }
    if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN && e.button.which != SDL_TOUCH_MOUSEID) {
        if (e.button.button == SDL_BUTTON_LEFT) {
            float x, y;
            if (SDL_RenderCoordinatesFromWindow(g_ren, e.button.x, e.button.y, &x, &y)) click(x, y);
        }
        return true;
    }
    if (e.type == SDL_EVENT_FINGER_DOWN) {
        click(e.tfinger.x * g_out_w, e.tfinger.y * g_out_h);
        return true;
    }
    if (e.type == SDL_EVENT_KEY_DOWN) {
        if (e.key.repeat) return true;
        const auto key = e.key.scancode;
        if (key == SDL_SCANCODE_ESCAPE || key == SDL_SCANCODE_AC_BACK) {
            back();
            return true;
        }
        if (mode == Mode::Listen) {
            if (controller) return true;
            if (key == SDL_SCANCODE_F11 || key == SDL_SCANCODE_F12 ||
                (key == SDL_SCANCODE_RETURN && (e.key.mod & SDL_KMOD_ALT))) {
                notice = "That shortcut belongs to the game window. Press another key.";
            } else if (key != SDL_SCANCODE_UNKNOWN && *SDL_GetScancodeName(key))
                accept_input(int(key));
        } else
            navigate((key == SDL_SCANCODE_DOWN) - (key == SDL_SCANCODE_UP),
                     (key == SDL_SCANCODE_RIGHT) - (key == SDL_SCANCODE_LEFT),
                     key == SDL_SCANCODE_RETURN || key == SDL_SCANCODE_SPACE);
        return true;
    }
    if (e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) {
        const auto b = e.gbutton.button;
        if (b == SDL_GAMEPAD_BUTTON_BACK || b == SDL_GAMEPAD_BUTTON_GUIDE) {
            back();
            return true;
        }
        if (mode == Mode::Listen) {
            if (controller && e.gbutton.which == device) accept_input(b);
        } else if (b == SDL_GAMEPAD_BUTTON_EAST)
            back();
        else
            navigate((b == SDL_GAMEPAD_BUTTON_DPAD_DOWN) - (b == SDL_GAMEPAD_BUTTON_DPAD_UP),
                     (b == SDL_GAMEPAD_BUTTON_DPAD_RIGHT) - (b == SDL_GAMEPAD_BUTTON_DPAD_LEFT),
                     b == SDL_GAMEPAD_BUTTON_SOUTH || b == SDL_GAMEPAD_BUTTON_START);
        return true;
    }
    if (e.type == SDL_EVENT_GAMEPAD_AXIS_MOTION && mode == Mode::Listen && controller &&
        e.gaxis.which == device) {
        if (e.gaxis.axis != SDL_GAMEPAD_AXIS_LEFT_TRIGGER && e.gaxis.axis != SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) {
            if (e.gaxis.value > 16384 || e.gaxis.value < -16384)
                notice = "The left stick moves the ship. Press a button or trigger to assign it.";
            return true;
        }
        int i = e.gaxis.axis == SDL_GAMEPAD_AXIS_RIGHT_TRIGGER;
        if (e.gaxis.value < 8000) trigger_ready[i] = true;
        if (trigger_ready[i] && e.gaxis.value > 16384) accept_input(int(SDL_GAMEPAD_BUTTON_COUNT) + i);
        return true;
    }
    return false;
}
