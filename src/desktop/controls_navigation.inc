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
    mode = Mode::Browse;
}

struct Layout {
    static constexpr int per_page = 10;
    static constexpr int pages = (count + per_page - 1) / per_page;
    const int page = selected_row == back_row ? 0 : std::clamp(selected_row,0,count-1) / per_page;
    SDL_FRect panel = quick.active() ? SDL_FRect{28,48,296,128} : SDL_FRect{20,6,312,212};
    SDL_FRect row(int i, float x, float w) const {
        if (i / per_page != page) return {};
        return {x,48.f+12*(i%per_page),w,11};
    }
    SDL_FRect cell(int i, bool pad) const { return row(i,pad ? 236 : 144,88); }
    SDL_FRect reset(bool pad) const { return {pad ? 236.f : 144.f,171,88,14}; }
    SDL_FRect page_button(bool next) const { return {next ? 108.f : 28.f,171,28,14}; }
    SDL_FRect quick_button() const { return {166,12,96,14}; }
    SDL_FRect back_button() const { return {panel.x+panel.w-66,panel.y+6,58,14}; }
    SDL_FRect device_button() const { return {236,31,88,14}; }
    SDL_FRect confirm(bool yes) const { return {yes ? 182.f : 76.f,130,94,16}; }
};

static bool hits(SDL_FRect r, float x, float y) {
    SDL_FPoint point{x, y};
    return SDL_PointInRectFloat(&point, &r);
}

static void back() {
    if (mode == Mode::Browse && !quick.active()) {
        // The pause menu owns the paused session. Close only its Controls page.
        active = false;
        return;
    }
    mode = Mode::Browse;
    quick.cancel();
    notice.clear();
}

static void activate() {
    notice.clear();
    if (selected_row == quick_row) quick.begin();
    else if (selected_row == back_row) back();
    else if (selected_row == -1) cycle_device(1);
    else if (selected_row == count) {
        mode = Mode::Reset;
        confirm_change = false;
    } else {
        if (keyboard_only(selected_row)) controller = false;
        mode = Mode::Listen;
    }
}

static void confirm() {
    if (!confirm_change) back();
    else if (mode == Mode::Reset) reset_device();
}

static void change_page(int delta) {
    const Layout layout;
    if (layout.pages <= 1) return;
    const int page = (layout.page + delta + layout.pages) % layout.pages;
    selected_row = page * layout.per_page;
    if (keyboard_only(selected_row)) controller = false;
    notice.clear();
}

static void click(float x, float y) {
    if (!native_menu::pointer(x,y)) return;
    Layout layout;
    if (mode == Mode::Reset) {
        if (hits(layout.confirm(true), x, y)) { confirm_change = true; confirm(); }
        else if (hits(layout.confirm(false), x, y)) back();
        return;
    }
    if (hits(layout.back_button(), x, y)) { back(); return; }
    if (quick.active()) return;
    for (bool next : {false, true}) {
        if (layout.pages > 1 && hits(layout.page_button(next), x, y)) {
            mode = Mode::Browse;
            change_page(next ? 1 : -1);
            return;
        }
    }
    if (hits(layout.quick_button(), x, y)) {
        mode = Mode::Browse;
        selected_row = quick_row;
        activate();
        return;
    }
    if (hits(layout.device_button(), x, y) && g_pads.size() > 1) {
        mode = Mode::Browse;
        selected_row = -1;
        cycle_device(1);
        controller = true;
        return;
    }
    for (int i = 0; i <= count; ++i) {
        for (bool pad : {false, true}) {
            if (pad && (!selected() || (i < count && keyboard_only(i)))) continue;
            if (!hits(i == count ? layout.reset(pad) : layout.cell(i, pad), x, y)) continue;
            selected_row = i;
            controller = pad;
            activate();
            return;
        }
    }
}

static void navigate(int dy, int dx, bool ok, bool repeating = false) {
    if (quick.active()) {
        if (repeating) return;
        // Only left-stick events reach navigate during capture. Its directions are fixed in play.
        if (quick.matches_stick(dx, dy)) accept_input(quick.fixed_stick, true);
        return;
    }
    if (mode == Mode::Listen) return;
    if (mode == Mode::Reset) {
        if (dx) confirm_change = dx > 0;
        if (ok) confirm();
        return;
    }
    if (ok) { activate(); return; }
    if (dx && selected_row == -1) cycle_device(dx);
    else if (dx && selected_row >= 0 && selected_row <= count)
        controller = dx > 0 && selected() && (selected_row == count || !keyboard_only(selected_row));
    if (dy) {
        if (repeating && ((selected_row == back_row && dy > 0) || (selected_row == quick_row && dy < 0))) return;
        selected_row += dy;
        if (selected_row == -1 && g_pads.size() < 2) selected_row += dy;
        if (selected_row < quick_row) selected_row = back_row;
        if (selected_row > back_row) selected_row = quick_row;
        if (selected_row >= 0 && selected_row < count && keyboard_only(selected_row)) controller = false;
    }
    if (dx || dy) notice.clear();
}

static bool event(const SDL_Event& e) {
    if (e.type == SDL_EVENT_GAMEPAD_REMOVED && e.gdevice.which == device) {
        device = 0;
        if (!quick.active() || !quick.step || quick.gamepad) {
            quick.cancel();
            mode = Mode::Browse;
        }
        controller = false;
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
    const bool capturing = mode == Mode::Listen || quick.active();
    if (e.type == SDL_EVENT_KEY_DOWN) {
        if (e.key.repeat) return true;
        const auto key = e.key.scancode;
        if (key == SDL_SCANCODE_ESCAPE || key == SDL_SCANCODE_AC_BACK)
            back();
        else if (mode == Mode::Browse && !capturing && (key == SDL_SCANCODE_PAGEUP || key == SDL_SCANCODE_PAGEDOWN))
            change_page(key == SDL_SCANCODE_PAGEUP ? -1 : 1);
        else if (!capturing)
            navigate((key == SDL_SCANCODE_DOWN) - (key == SDL_SCANCODE_UP),
                     (key == SDL_SCANCODE_RIGHT) - (key == SDL_SCANCODE_LEFT),
                     key == SDL_SCANCODE_RETURN || key == SDL_SCANCODE_SPACE);
        else if (key == SDL_SCANCODE_F10 || key == SDL_SCANCODE_F11 || key == SDL_SCANCODE_F12 ||
                 (key == SDL_SCANCODE_RETURN && (e.key.mod & SDL_KMOD_ALT)))
            notice = "Game shortcut. Try another key.";
        else if (key != SDL_SCANCODE_UNKNOWN && *SDL_GetScancodeName(key))
            accept_input(int(key), false);
        return true;
    }
    if (e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN || e.type == SDL_EVENT_GAMEPAD_AXIS_MOTION) {
        const bool axis = e.type == SDL_EVENT_GAMEPAD_AXIS_MOTION;
        const auto* pad = selected();
        if (!pad || (capturing && pad->id != (axis ? e.gaxis.which : e.gbutton.which))) return true;
        device = pad->id;
        if (axis) {
            if (pad->id != e.gaxis.which) return true;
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
            if (b == SDL_GAMEPAD_BUTTON_BACK || b == SDL_GAMEPAD_BUTTON_GUIDE) back();
            else if (capturing) accept_input(b, true);
            else if (b == SDL_GAMEPAD_BUTTON_EAST) back();
            else if (mode == Mode::Browse && (b == SDL_GAMEPAD_BUTTON_LEFT_SHOULDER || b == SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER))
                change_page(b == SDL_GAMEPAD_BUTTON_LEFT_SHOULDER ? -1 : 1);
            else if (b == SDL_GAMEPAD_BUTTON_SOUTH || b == SDL_GAMEPAD_BUTTON_START) navigate(0, 0, true);
        }
        return true;
    }
    return false;
}
