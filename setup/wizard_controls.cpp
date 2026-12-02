#include "wizard.h"
#include "../src/desktop/control_assignment.h"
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
    std::vector<ControlRow> rows{{0, "Start"}, {1, "Fire / lock-on"}, {2, "Bomb"}, {3, "Switch web"}};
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
    scroll_to_binding = true;
    feedback.clear();
    error_message.clear();
}

void Wizard::assign_control(bool pad, SDL_JoystickID id, int input) {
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
    terra_controls::assign(after, target, input);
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
    auto rows = control_rows();
    auto current = std::find_if(rows.begin(), rows.end(), [&](const ControlRow &r) { return r.binding == binding_index; });
    select_control(current != rows.end() && ++current != rows.end() ? current->binding : -1, pad);
}

void Wizard::handle_event(const SDL_Event &e) {
    if (e.type == SDL_EVENT_QUIT ||
        (e.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED && e.window.windowID == SDL_GetWindowID(window))) {
        if (!dialog_open() && (page != Page::Picture || save_options())) {
            quit_requested = true;
            progress.cancel = true;
        }
    }
    if (e.type == SDL_EVENT_DROP_FILE && e.drop.data && !dialog_open()) {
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
            SDL_CloseGamepad(it->second);
            controllers.erase(it);
        }
    }
    if (page != Page::Controls || !(SDL_GetWindowFlags(window) & SDL_WINDOW_INPUT_FOCUS))
        return;
    if (e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat) {
        auto sc = e.key.scancode;
        if (sc == SDL_SCANCODE_ESCAPE || sc == SDL_SCANCODE_AC_BACK ||
            (binding_index < 0 && sc == SDL_SCANCODE_RETURN)) {
            show_page(Page::Ready);
        } else if (binding_index >= 0) {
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
        if (controllers.empty() || id != controllers.begin()->first) return;
        if (axis) {
            if (e.gaxis.axis != SDL_GAMEPAD_AXIS_LEFT_TRIGGER && e.gaxis.axis != SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) return;
            const int i = e.gaxis.axis == SDL_GAMEPAD_AXIS_RIGHT_TRIGGER;
            if (e.gaxis.value < 8000) trigger_ready[i] = true;
            if (e.gaxis.value > 16384 && trigger_ready[i]) {
                trigger_ready[i] = false;
                if (binding_index >= 0) assign_control(true, id, SDL_GAMEPAD_BUTTON_COUNT + i);
            }
        } else {
            const auto b = e.gbutton.button;
            if (b == SDL_GAMEPAD_BUTTON_BACK || b == SDL_GAMEPAD_BUTTON_GUIDE ||
                (binding_index < 0 && (b == SDL_GAMEPAD_BUTTON_SOUTH || b == SDL_GAMEPAD_BUTTON_START))) {
                show_page(Page::Ready);
            } else if (binding_index >= 0) {
                assign_control(true, id, b);
            }
        }
    }
}

} // namespace setup
