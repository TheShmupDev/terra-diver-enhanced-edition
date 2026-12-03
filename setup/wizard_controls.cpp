#include "wizard.h"
#include <algorithm>
#include <sstream>

namespace setup {
std::string Wizard::pad_section(SDL_JoystickID id) const {
    char guid[33];
    SDL_GUIDToString(SDL_GetGamepadGUIDForID(id), guid, sizeof guid);
    return std::string("gamepad ") + guid;
}

std::string Wizard::gamepad_binding(SDL_JoystickID id, int i) const {
    return preferences.get(pad_section(id), binding_key(i),
                           preferences.get("gamepad", binding_key(i), pad_default(i)));
}

std::string Wizard::friendly_pad(SDL_Gamepad *pad, const std::string &value) const {
    if (value == "start")
        return "Start / Menu";
    if (value == "lefttrigger")
        return "Left trigger";
    if (value == "righttrigger")
        return "Right trigger";
    auto b = SDL_GetGamepadButtonFromString(value.c_str());
    if (b == SDL_GAMEPAD_BUTTON_DPAD_UP) return "D-pad up";
    if (b == SDL_GAMEPAD_BUTTON_DPAD_DOWN) return "D-pad down";
    if (b == SDL_GAMEPAD_BUTTON_DPAD_LEFT) return "D-pad left";
    if (b == SDL_GAMEPAD_BUTTON_DPAD_RIGHT) return "D-pad right";
    if (b == SDL_GAMEPAD_BUTTON_LEFT_STICK)
        return "Left stick click (L3)";
    if (b == SDL_GAMEPAD_BUTTON_LEFT_SHOULDER)
        return "Left shoulder";
    if (b == SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER)
        return "Right shoulder";
    if (b >= SDL_GAMEPAD_BUTTON_SOUTH && b <= SDL_GAMEPAD_BUTTON_NORTH) {
        switch (SDL_GetGamepadButtonLabel(pad, b)) {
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
    return value;
}

int Wizard::pad_input(const std::string &name) {
    if (name == "lefttrigger")
        return SDL_GAMEPAD_BUTTON_COUNT;
    if (name == "righttrigger")
        return SDL_GAMEPAD_BUTTON_COUNT + 1;
    return SDL_GetGamepadButtonFromString(name.c_str());
}

std::vector<Wizard::ControlRow> Wizard::control_rows() const {
    std::vector<ControlRow> rows{{4, "Up"}, {5, "Down"}, {6, "Left"}, {7, "Right"},
                                 {1, "Shot / lock-on"}, {2, "Bomb"}, {3, "Radar switch"}, {0, "Start"}};
    if (has_saturn) rows.push_back({saturn_l, "Autofire (Saturn)"});
    if (has_arcade) {
        rows.push_back({10, "Autofire (arcade)"});
        rows.push_back({coin_binding, "Coin (arcade)"});
    }
    for (int i = 0; i < terra_shortcuts::Count; ++i)
        rows.push_back({guest_bindings + i, terra_shortcuts::definitions[i].label});
    return rows;
}

void Wizard::select_control(int binding, bool pad) {
    binding_index = binding;
    binding_gamepad = pad;
    quick_controls.cancel();
    feedback.clear();
    error_message.clear();
}

void Wizard::assign_control(bool pad, SDL_JoystickID id, int input) {
    const bool guided = quick_controls.active();
    if (guided) {
        if (!quick_controls.capture(input, pad, feedback)) return;
    } else if (binding_index < 0 || binding_gamepad != pad) return;
    const auto section = pad ? pad_section(id) : std::string("keyboard");
    // The arcade keyboard uses Saturn X for coin. The controller has its own coin binding.
    const int target = !pad && binding_index == coin_binding ? saturn_x : binding_index;
    terra_controls::Bindings before(binding_count);
    for (int i = 0; i < binding_count; ++i) {
        if (!pad && i == coin_binding) continue;
        // Saturn X and shoulder actions are independent of the arcade coin switch.
        if (pad && target == coin_binding && (i == saturn_x || i == saturn_l || i == saturn_r)) continue;
        if (pad && target == saturn_l && i == coin_binding) continue;
        std::istringstream names(pad ? gamepad_binding(id, i)
                                     : preferences.get(section, binding_key(i), keyboard_default(i)));
        for (std::string name; std::getline(names, name, ',');) {
            name = trim(name);
            int value = pad ? pad_input(name) : name == "Comma" ? SDL_SCANCODE_COMMA
                                                                : SDL_GetScancodeFromName(name.c_str());
            if (pad ? value >= 0 : value != SDL_SCANCODE_UNKNOWN)
                before[i].push_back(value);
        }
    }
    auto after = before;
    if (guided) {
        if (!quick_controls.apply(after, guest, quick_arcade)) {
            error_message = "This edition is missing a control.";
            return;
        }
    } else {
        for (int i = 0; i < binding_count; ++i) {
            if (i != target && std::find(before[i].begin(), before[i].end(), input) != before[i].end()) {
                feedback = "That input is already assigned. Choose another.";
                return;
            }
        }
        terra_controls::assign(after, target, input);
    }
    if (before != after) {
        auto next = preferences;
        for (int i = 0; i < binding_count; ++i) {
            if (before[i] == after[i]) continue;
            std::string names;
            for (int value : after[i]) {
                if (!names.empty()) names += ", ";
                if (!pad) names += value == SDL_SCANCODE_COMMA ? "Comma" : SDL_GetScancodeName(SDL_Scancode(value));
                else if (value == SDL_GAMEPAD_BUTTON_COUNT) names += "lefttrigger";
                else if (value == SDL_GAMEPAD_BUTTON_COUNT + 1) names += "righttrigger";
                else names += SDL_GetGamepadStringForButton(SDL_GamepadButton(value));
            }
            next.set(section, binding_key(i), names);
        }
        try {
            next.save();
            preferences = std::move(next);
        } catch (const std::exception &e) {
            error_message = e.what();
            return;
        }
    }
    select_control(-1, pad);
    feedback = guided ? "Quick Setup complete." : "Binding saved.";
}

void Wizard::handle_event(const SDL_Event &e) {
    if (update.busy() && e.type != SDL_EVENT_GAMEPAD_REMOVED && e.type != SDL_EVENT_GAMEPAD_ADDED) return;
    if (e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN ||
        (e.type == SDL_EVENT_GAMEPAD_AXIS_MOTION && std::abs(int(e.gaxis.value)) > 16000)) {
        pad_mode = true;
        const auto id = e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN ? e.gbutton.which : e.gaxis.which;
        if (!capturing_control() && id != active_controller) use_controller(id);
    }
    if (e.type == SDL_EVENT_KEY_DOWN || e.type == SDL_EVENT_MOUSE_BUTTON_DOWN || e.type == SDL_EVENT_FINGER_DOWN)
        pad_mode = false;
    if (e.type == SDL_EVENT_QUIT ||
        (e.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED && e.window.windowID == SDL_GetWindowID(window))) {
        if (!dialog_open() && (page != Page::Picture || save_options())) {
            quit_requested = true;
            progress.cancel = true;
        }
    }
    // SDL delivers macOS browser URL opens as file-drop events, even on cold launch.
    if (e.type == SDL_EVENT_DROP_FILE && e.drop.data && std::string_view(e.drop.data).rfind("terradiver:", 0) == 0) {
        auto id = watch_replay_id(e.drop.data);
        if (!id.empty()) pending_watch_id = id;
        return;
    }
    if (e.type == SDL_EVENT_DROP_FILE && e.drop.data && !dialog_open() && !choosing_path) {
        if (page == Page::Replays && !replay_transfer.valid()) {
            import_replay(fs::u8path(e.drop.data));
        } else if (page == Page::Files || page == Page::Experimental ||
                   (page == Page::Ready && ps_disc::recognizes(fs::u8path(e.drop.data)))) {
            if (quick_install) pause_install();
            dropped_paths.emplace_back(e.drop.data);
        }
    }
    if (e.type == SDL_EVENT_GAMEPAD_ADDED)
        open_controller(e.gdevice.which);
    if (e.type == SDL_EVENT_GAMEPAD_REMOVED) {
        auto it = controllers.find(e.gdevice.which);
        if (it != controllers.end()) {
            if (it->first == active_controller && capturing_control() &&
                (quick_controls.active() ? (quick_controls.step == 0 || quick_controls.gamepad) : binding_gamepad)) {
                select_control(-1, false);
                feedback = "Controller disconnected.";
            }
            SDL_CloseGamepad(it->second);
            controllers.erase(it);
            if (active_controller == e.gdevice.which) {
                active_controller = 0;
                if (!controllers.empty()) use_controller(controllers.begin()->first);
                else pad_mode = false;
            }
        }
    }
    if (page != Page::Controls || !(SDL_GetWindowFlags(window) & SDL_WINDOW_INPUT_FOCUS))
        return;
    if (e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat) {
        auto sc = e.key.scancode;
        if (sc == SDL_SCANCODE_ESCAPE || sc == SDL_SCANCODE_AC_BACK) {
            if (capturing_control()) select_control(-1, false);
        } else if (capturing_control()) {
            if (sc == SDL_SCANCODE_F11 || sc == SDL_SCANCODE_F12 ||
                (sc == SDL_SCANCODE_RETURN && (e.key.mod & SDL_KMOD_ALT))) {
                feedback = "Game shortcut. Try another key.";
            } else if (sc != SDL_SCANCODE_UNKNOWN && *SDL_GetScancodeName(sc)) {
                assign_control(false, 0, int(sc));
            }
        }
    } else if (e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN || e.type == SDL_EVENT_GAMEPAD_AXIS_MOTION) {
        const bool axis = e.type == SDL_EVENT_GAMEPAD_AXIS_MOTION;
        auto id = axis ? e.gaxis.which : e.gbutton.which;
        if (id != active_controller) return;
        if (axis) {
            if (quick_controls.active() && (e.gaxis.axis == SDL_GAMEPAD_AXIS_LEFTX || e.gaxis.axis == SDL_GAMEPAD_AXIS_LEFTY)) {
                const int direction = (e.gaxis.value > 20000) - (e.gaxis.value < -20000);
                const bool horizontal = e.gaxis.axis == SDL_GAMEPAD_AXIS_LEFTX;
                if (quick_controls.matches_stick(horizontal ? direction : 0, horizontal ? 0 : direction))
                    assign_control(true, id, quick_controls.fixed_stick);
                return;
            }
            if (e.gaxis.axis != SDL_GAMEPAD_AXIS_LEFT_TRIGGER && e.gaxis.axis != SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) return;
            const int i = e.gaxis.axis == SDL_GAMEPAD_AXIS_RIGHT_TRIGGER;
            if (e.gaxis.value < 8000) trigger_ready[i] = true;
            if (e.gaxis.value > 16384 && trigger_ready[i]) {
                trigger_ready[i] = false;
                if (capturing_control()) assign_control(true, id, SDL_GAMEPAD_BUTTON_COUNT + i);
            }
        } else {
            const auto b = e.gbutton.button;
            if (b == SDL_GAMEPAD_BUTTON_BACK || b == SDL_GAMEPAD_BUTTON_GUIDE) {
                if (capturing_control()) select_control(-1, false);
            } else if (capturing_control()) {
                assign_control(true, id, b);
            }
        }
    }
}

} // namespace setup
