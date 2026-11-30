// In-game editor for the SDL input maps used by read_pads().
namespace controls {
struct Action {
    const char* key;
    const char* label;
    uint16_t bit;
};
static constexpr Action actions[] = {{"a", "A   Fire / lock-on", B_A},
                                     {"b", "B   Bomb", B_B},
                                     {"c", "C   Switch web", B_C},
#ifdef TERRA_STV
                                     {"z", "Autofire (hold)", B_Z},
#else
                                     {"l", "L   Autofire (hold)", B_L},
#endif
                                     {"start", "Start", B_START},
                                     {"up", "Move up", B_UP},
                                     {"down", "Move down", B_DOWN},
                                     {"left", "Move left", B_LEFT},
                                     {"right", "Move right", B_RIGHT},
#ifdef TERRA_STV
                                     {"x", "Insert coin", B_X},
#else
                                     {"x", "Saturn X", B_X},
#endif
                                     {"y", "Saturn Y", B_Y},
#ifdef TERRA_STV
                                     {"l", "Cabinet Test (P1)", B_L},
                                     {"r", "Cabinet Service (P1)", B_R}};
#else
                                     {"z", "Saturn Z", B_Z},
                                     {"r", "R   Autofire (hold)", B_R}};
#endif
static constexpr int count = int(std::size(actions));
enum class Mode { Browse, Listen, Swap, Reset };
static Mode mode;
static bool active, controller, confirm_yes, trigger_ready[2];
static int row, other, candidate;
static SDL_JoystickID last_pad, device;
static std::string notice;
static int stick_direction[kHostSlots][2];

// A deliberate tilt is one menu step. Small movements near the threshold
// cannot repeatedly change a setting while the player is holding the stick.
static bool stick_step(const SDL_GamepadAxisEvent& event, int& dx, int& dy) {
    if (event.axis != SDL_GAMEPAD_AXIS_LEFTX && event.axis != SDL_GAMEPAD_AXIS_LEFTY) return false;
    const int slot = g_slots.slot_of(event.which);
    if (slot < 0 || (active && mode == Mode::Listen)) return false;
    int& held = stick_direction[slot][event.axis == SDL_GAMEPAD_AXIS_LEFTY];
    if (std::abs(int(event.value)) < 8000) held = 0;
    const int direction = (event.value > 20000) - (event.value < -20000);
    if (!direction || held == direction) return false;
    held = direction;
    dx = event.axis == SDL_GAMEPAD_AXIS_LEFTX ? direction : 0;
    dy = event.axis == SDL_GAMEPAD_AXIS_LEFTY ? direction : 0;
    last_pad = event.which;
    return true;
}

static const OpenPad* selected() {
    if (auto* pad = open_pad(device)) return pad;
    return g_pads.empty() ? nullptr : &g_pads.front();
}

static void open() {
    active = true;
    mode = Mode::Browse;
    device = last_pad;
    controller = last_pad && open_pad(last_pad);
    if (auto* p = selected()) device = p->id;
    row = 0;
    notice.clear();
}

static std::string section(bool pad) {
    if (!pad) return "keyboard";
    if (auto* p = selected()) {
        char guid[33];
        SDL_GUIDToString(SDL_GetGamepadGUIDForID(p->id), guid, sizeof guid);
        return std::string("gamepad ") + guid;
    }
    return "gamepad";
}

static std::vector<int> bindings(int action, bool pad) {
    std::vector<int> inputs;
    if (!pad) {
        for (const auto& [key, bit] : g_keys)
            if (bit == actions[action].bit) inputs.push_back(int(key));
    } else if (const auto* p = selected()) {
        for (const auto& input : p->map.inputs) {
            if (input.bit != actions[action].bit) continue;
            if (input.button >= 0)
                inputs.push_back(input.button);
            else
                inputs.push_back(int(SDL_GAMEPAD_BUTTON_COUNT) +
                                 (input.axis == SDL_GAMEPAD_AXIS_RIGHT_TRIGGER));
        }
    }
    return inputs;
}

static std::string name_of(int value, bool pad, bool display) {
    if (!pad) {
        if (value == SDL_SCANCODE_COMMA) return display ? "," : "Comma";
        return SDL_GetScancodeName(SDL_Scancode(value));
    }
    if (value == SDL_GAMEPAD_BUTTON_COUNT) return display ? "Left trigger" : "lefttrigger";
    if (value == SDL_GAMEPAD_BUTTON_COUNT + 1) return display ? "Right trigger" : "righttrigger";
    auto button = SDL_GamepadButton(value);
    const char* name = SDL_GetGamepadStringForButton(button);
    if (display) {
        if (button <= SDL_GAMEPAD_BUTTON_NORTH) {
            if (auto* p = selected()) {
                switch (SDL_GetGamepadButtonLabel(p->pad, button)) {
                case SDL_GAMEPAD_BUTTON_LABEL_A:
                    return "A";
                case SDL_GAMEPAD_BUTTON_LABEL_B:
                    return "B";
                case SDL_GAMEPAD_BUTTON_LABEL_X:
                    return "X";
                case SDL_GAMEPAD_BUTTON_LABEL_Y:
                    return "Y";
                case SDL_GAMEPAD_BUTTON_LABEL_CROSS:
                    return "Cross";
                case SDL_GAMEPAD_BUTTON_LABEL_CIRCLE:
                    return "Circle";
                case SDL_GAMEPAD_BUTTON_LABEL_SQUARE:
                    return "Square";
                case SDL_GAMEPAD_BUTTON_LABEL_TRIANGLE:
                    return "Triangle";
                default:
                    break;
                }
            }
            const char* face[] = {"Bottom face", "Right face", "Left face", "Top face"};
            return face[value];
        }
        switch (button) {
        case SDL_GAMEPAD_BUTTON_DPAD_UP:
            return "D-pad up";
        case SDL_GAMEPAD_BUTTON_DPAD_DOWN:
            return "D-pad down";
        case SDL_GAMEPAD_BUTTON_DPAD_LEFT:
            return "D-pad left";
        case SDL_GAMEPAD_BUTTON_DPAD_RIGHT:
            return "D-pad right";
        case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER:
            return "Left shoulder";
        case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER:
            return "Right shoulder";
        case SDL_GAMEPAD_BUTTON_LEFT_STICK:
            return "Left stick click";
        case SDL_GAMEPAD_BUTTON_RIGHT_STICK:
            return "Right stick click";
        case SDL_GAMEPAD_BUTTON_START:
            return "Start / Menu";
        default:
            break;
        }
    }
    return name ? name : "";
}

static std::string joined(const std::vector<int>& list, bool pad, bool display) {
    std::string result;
    for (int v : list) {
        if (!result.empty()) result += display ? " / " : ", ";
        result += name_of(v, pad, display);
    }
    return result;
}

static void store(Settings next) {
    std::swap(next, g_settings);
    if (host_settings_save()) {
        host_rebind();
        notice = g_settings_path.empty() ? "Applied for this session." : "Saved.";
    } else {
        std::swap(next, g_settings);
        notice = "Could not save. Your previous bindings are still active.";
    }
    mode = Mode::Browse;
}

static void assign() {
    Settings next = g_settings;
    auto target = bindings(row, controller);
    const auto profile = section(controller);
    if (mode == Mode::Swap) {
        auto source = bindings(other, controller);
        auto it = std::find(source.begin(), source.end(), candidate);
        if (it == source.end()) {
            mode = Mode::Browse;
            return;
        }
        if (target.empty() || std::find(source.begin(), source.end(), target.front()) != source.end())
            source.erase(it);
        else
            *it = target.front();
        next.set(profile, actions[other].key, joined(source, controller, false));
    }
    if (target.empty())
        target.push_back(candidate);
    else
        target.front() = candidate;
    next.set(profile, actions[row].key, joined(target, controller, false));
    store(std::move(next));
}

static void accept_input(int value) {
    auto current = bindings(row, controller);
    if (std::find(current.begin(), current.end(), value) != current.end()) {
        mode = Mode::Browse;
        notice = "Already assigned.";
        return;
    }
    candidate = value;
    other = -1;
    for (int i = 0; i < count; ++i) {
        if (i == row) continue;
        auto list = bindings(i, controller);
        if (std::find(list.begin(), list.end(), value) == list.end()) continue;
        if (other >= 0) {
            notice = "Several actions use that input. Choose another.";
            return;
        }
        other = i;
    }
    if (other >= 0) {
        mode = Mode::Swap;
        confirm_yes = true;
    } else
        assign();
}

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
    if (row < 0) {
        cycle_device(1);
        return;
    }
    const auto* p = selected();
    if (controller && !p) {
        notice = "Connect a controller to change its buttons.";
        return;
    }
    notice.clear();
    if (row == count) {
        mode = Mode::Reset;
        confirm_yes = false;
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
    Layout l;
    if (mode == Mode::Swap || mode == Mode::Reset) {
        if (hits(l.confirm(true), x, y))
            activate();
        else if (hits(l.confirm(false), x, y))
            back();
        return;
    }
    if (hits(l.back_button(), x, y)) {
        back();
        return;
    }
    if (mode == Mode::Listen) return;
    if (hits(l.device_button(), x, y) && g_pads.size() > 1) {
        row = -1;
        cycle_device(1);
        return;
    }
    for (int i = 0; i <= count; ++i)
        for (bool pad : {false, true})
            if (hits(i == count ? l.reset(pad) : l.cell(i, pad), x, y)) {
                row = i;
                controller = pad;
                activate();
                return;
            }
}

static void navigate(int dy, int dx, bool ok) {
    if (mode == Mode::Swap || mode == Mode::Reset) {
        if (dx) confirm_yes = dx > 0;
        if (ok) {
            if (confirm_yes)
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
    if (dx && row < 0)
        cycle_device(dx);
    else if (dx)
        controller = dx > 0 && selected();
    if (dy) {
        int first = g_pads.size() > 1 ? -1 : 0;
        if (row < first) row = 0;
        row += dy;
        if (row < first) row = count;
        if (row > count) row = first;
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

static void draw() {
    const Layout l;
    const SDL_FColor panel{.075f, .086f, .11f, .99f}, field{.15f, .17f, .21f, 1}, ink{.94f, .95f, .98f, 1};
    const SDL_FColor muted{.70f, .73f, .79f, 1}, focus{.27f, .42f, .66f, 1}, outline{.63f, .78f, 1, 1};
    SDL_SetRenderDrawColorFloat(g_ren, 0, 0, 0, .64f);
    SDL_RenderFillRect(g_ren, nullptr);
    ui_fill_rounded(l.panel, 16 * l.u, panel);
    auto label = [&](SDL_FRect r, const std::string& text, float size, SDL_FColor color, bool bold,
                     bool left = false) {
        float px = size * l.u;
        float width = ui_text_width(px, text, bold);
        if (width > r.w - 10 * l.u && width > 0) px *= (r.w - 10 * l.u) / width;
        ui_text(left ? r.x + 5 * l.u : r.x + r.w / 2, r.y + r.h / 2, px, text, color, bold,
                left ? UiAlign::Left : UiAlign::Centre);
    };
    auto button = [&](SDL_FRect r, const std::string& value, bool chosen) {
        if (chosen) ui_fill_rounded({r.x - l.u, r.y - l.u, r.w + 2 * l.u, r.h + 2 * l.u}, 6 * l.u, outline);
        ui_fill_rounded(r, 5 * l.u, chosen ? focus : field);
        label(r, value, 16, ink, chosen);
    };
    label(l.box(17, 9, 300, 36), "Controls", 25, ink, true, true);
    button(l.back_button(), mode == Mode::Listen ? "Cancel" : "Back", false);
    label(l.box(17, 52, 205, 32), "Default action", 15, muted, true, true);
    label(l.box(224, 52, 216, 32), "P1 keyboard", 16, ink, true);
    const OpenPad* pad = selected();
    std::string device_name = "Connect a controller";
    if (pad) {
        const char* name = SDL_GetGamepadName(pad->pad);
        device_name = "P" + std::to_string(g_slots.slot_of(pad->id) + 1) + "  " + (name ? name : "Controller");
        if (g_pads.size() > 1) device_name += "  >";
    }
    if (g_pads.size() > 1)
        button(l.device_button(), device_name, row < 0);
    else
        label(l.device_button(), device_name, 16, pad ? ink : muted, true);
    for (int i = 0; i < count; ++i) {
        label(l.box(17, 91 + 32 * i, 201, 30), actions[i].label, 16, ink, i < 4, true);
        for (bool is_pad : {false, true}) {
            if (is_pad && !pad) {
                label(l.cell(i, true), "-", 16, muted, false);
                continue;
            }
            auto value = joined(bindings(i, is_pad), is_pad, true);
            if (value.empty()) value = "Unassigned";
            bool chosen = row == i && controller == is_pad;
            if (chosen && mode == Mode::Listen) value = is_pad ? "Press a button..." : "Press a key...";
            button(l.cell(i, is_pad), value, chosen);
        }
    }
    button(l.reset(false), "Reset keyboard", row == count && !controller);
    button(l.reset(true), "Reset controller", row == count && controller);
    std::string hint = notice;
    if (hint.empty()) {
        if (mode == Mode::Listen)
            hint = "Esc or controller Back cancels.";
        else
            hint = "Use arrows, D-pad or left stick. Enter or the bottom face button changes a binding.";
    }
    label(l.box(17, 558, 646, 27), hint, 16, muted, false, true);
    if (mode != Mode::Swap && mode != Mode::Reset) return;
    SDL_SetRenderDrawColorFloat(g_ren, 0, 0, 0, .68f);
    SDL_RenderFillRect(g_ren, &l.panel);
    ui_fill_rounded(l.box(104, 218, 472, 165), 12 * l.u, panel);
    const bool swap = mode == Mode::Swap;
    std::string title = swap         ? "Reassign " + name_of(candidate, controller, true) + "?"
                        : controller ? "Reset this controller?"
                                     : "Reset the keyboard?";
    std::string detail;
    if (swap) {
        auto old = bindings(row, controller);
        if (!old.empty())
            detail =
                std::string(actions[other].label) + " will use " + name_of(old.front(), controller, true) + ".";
        else
            detail = std::string("Remove this input from ") + actions[other].label + ".";
    } else
        detail = "Restore the default button assignments for this device.";
    label(l.box(116, 237, 448, 36), title, 22, ink, true);
    label(l.box(116, 277, 448, 29), detail, 16, muted, false);
    button(l.confirm(false), "Cancel", !confirm_yes);
    button(l.confirm(true), swap ? "Reassign" : "Reset", confirm_yes);
}
} // namespace controls
