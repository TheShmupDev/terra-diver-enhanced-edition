static void cycle_device(int step) {
    if (g_pads.size() < 2) return;
    const auto at = selected() - g_pads.data();
    const int n = int(g_pads.size());
    device = g_pads[(int(at) + step + n) % n].id;
    const auto* p = selected();
    for (int i = 0; i < 2; ++i)
        trigger_ready[i] = SDL_GetGamepadAxis(p->pad, i ? SDL_GAMEPAD_AXIS_RIGHT_TRIGGER : SDL_GAMEPAD_AXIS_LEFT_TRIGGER) < 8000;
    notice.clear();
}

static void reset_device() {
    Settings next = g_settings, defaults;
    const auto profile = section(controller);
    for (int i = 0; i < count; ++i)
        if (!controller || !keyboard_only(i)) {
            const auto key = action_key(i, controller);
            next.set(profile, key, defaults.get(controller ? "gamepad" : "keyboard", key));
        }
    if (store(std::move(next))) selected_row = 0;
    resetting = false;
}

struct Layout {
    float u = std::min({display_scale(), 0.96f * g_out_w / 680.f, 0.96f * g_out_h / 662.f});
    SDL_FRect panel{(g_out_w - 680 * u) / 2, (g_out_h - 662 * u) / 2, 680 * u, 662 * u};
    SDL_FRect box(float x, float y, float w, float h) const {
        return {panel.x + x * u, panel.y + y * u, w * u, h * u};
    }
    SDL_FRect row(int i, float x, float width) const {
        constexpr int pitch = 472 / count;
        return box(x, 88 + pitch * i, width, pitch - 3);
    }
    SDL_FRect cell(int i, bool pad) const { return row(i, pad ? 448 : 230, 208); }
    SDL_FRect reset(bool pad) const { return box(pad ? 448 : 230, 564, 208, 36); }
    SDL_FRect back_button() const { return box(520, 16, 136, 34); }
    SDL_FRect device_button() const { return box(448, 52, 208, 32); }
    SDL_FRect confirm(bool yes) const { return box(yes ? 346 : 140, 321, 194, 38); }
};

static bool hits(SDL_FRect r, float x, float y) {
    SDL_FPoint point{x, y};
    return SDL_PointInRectFloat(&point, &r);
}

static void click(float x, float y) {
    Layout layout;
    if (hits(layout.back_button(), x, y)) {
        menu_close();
        return;
    }
    if (resetting) {
        if (hits(layout.confirm(true), x, y)) reset_device();
        else if (hits(layout.confirm(false), x, y)) resetting = false;
        return;
    }
    if (hits(layout.device_button(), x, y) && g_pads.size() > 1) {
        cycle_device(1);
        controller = true;
        if (selected_row < 0 || selected_row >= count) selected_row = 0;
        return;
    }
    for (int i = 0; i <= count; ++i) {
        for (bool pad : {false, true}) {
            if (pad && (!selected() || (i < count && keyboard_only(i)))) continue;
            if (!hits(i == count ? layout.reset(pad) : layout.cell(i, pad), x, y)) continue;
            selected_row = i;
            controller = pad;
            notice.clear();
            resetting = i == count;
            confirm_reset = false;
            return;
        }
        if (i < count && hits(layout.row(i, 19, 203), x, y)) {
            selected_row = i;
            notice.clear();
            return;
        }
    }
}

// The stick can skip rows without consuming a digital button assignment.
static void navigate(int dy, int dx, bool ok) {
    if (resetting) {
        if (dx) confirm_reset = dx > 0;
        if (ok && confirm_reset) reset_device();
        else if (ok) resetting = false;
        return;
    }
    if (ok) {
        if (selected_row == back_row) menu_close();
        else if (selected_row == count && (!controller || selected())) {
            resetting = true;
            confirm_reset = false;
        } else if (selected_row < 0) cycle_device(1);
        return;
    }
    if (dx && selected_row < 0) cycle_device(dx);
    else if (dx) controller = dx > 0 && selected();
    if (dy) {
        const int first = g_pads.size() > 1 ? -1 : 0;
        selected_row += dy;
        if (selected_row < first) selected_row = back_row;
        if (selected_row > back_row) selected_row = first;
    }
    if (dx || dy) notice.clear();
}

static bool event(const SDL_Event& e) {
    if (e.type == SDL_EVENT_GAMEPAD_REMOVED && e.gdevice.which == device) {
        device = 0;
        controller = resetting = false;
        trigger_ready[0] = trigger_ready[1] = true;
        notice = "Controller disconnected.";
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
    const bool capturing = !resetting && selected_row >= 0 && selected_row < count;
    if (e.type == SDL_EVENT_KEY_DOWN) {
        if (e.key.repeat) return true;
        const auto key = e.key.scancode;
        if (key == SDL_SCANCODE_ESCAPE || key == SDL_SCANCODE_AC_BACK)
            menu_close();
        else if (!capturing)
            navigate((key == SDL_SCANCODE_DOWN) - (key == SDL_SCANCODE_UP),
                     (key == SDL_SCANCODE_RIGHT) - (key == SDL_SCANCODE_LEFT),
                     key == SDL_SCANCODE_RETURN || key == SDL_SCANCODE_SPACE);
        else if (key == SDL_SCANCODE_F11 || key == SDL_SCANCODE_F12 ||
                 (key == SDL_SCANCODE_RETURN && (e.key.mod & SDL_KMOD_ALT)))
            notice = "Game shortcut. Try another key.";
        else if (key != SDL_SCANCODE_UNKNOWN && *SDL_GetScancodeName(key))
            accept_input(int(key), false);
        return true;
    }
    if (e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN || e.type == SDL_EVENT_GAMEPAD_AXIS_MOTION) {
        const bool axis = e.type == SDL_EVENT_GAMEPAD_AXIS_MOTION;
        const auto* pad = selected();
        if (!pad || pad->id != (axis ? e.gaxis.which : e.gbutton.which)) return true;
        device = pad->id;
        if (axis) {
            if (e.gaxis.axis != SDL_GAMEPAD_AXIS_LEFT_TRIGGER && e.gaxis.axis != SDL_GAMEPAD_AXIS_RIGHT_TRIGGER)
                return true;
            int i = e.gaxis.axis == SDL_GAMEPAD_AXIS_RIGHT_TRIGGER;
            if (e.gaxis.value < 8000) trigger_ready[i] = true;
            if (e.gaxis.value > 16384 && trigger_ready[i]) {
                trigger_ready[i] = false;
                if (capturing) accept_input(int(SDL_GAMEPAD_BUTTON_COUNT) + i, true);
            }
        } else {
            const auto b = e.gbutton.button;
            if (b == SDL_GAMEPAD_BUTTON_BACK || b == SDL_GAMEPAD_BUTTON_GUIDE) menu_close();
            else if (capturing) accept_input(b, true);
            else navigate((b == SDL_GAMEPAD_BUTTON_DPAD_DOWN) - (b == SDL_GAMEPAD_BUTTON_DPAD_UP),
                          (b == SDL_GAMEPAD_BUTTON_DPAD_RIGHT) - (b == SDL_GAMEPAD_BUTTON_DPAD_LEFT),
                          b == SDL_GAMEPAD_BUTTON_SOUTH || b == SDL_GAMEPAD_BUTTON_START);
        }
        return true;
    }
    return false;
}
