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
    return preferences.get(pad_section(id), binding_keys[i],
                           preferences.get("gamepad", binding_keys[i], pad_defaults[i]));
}

std::string Wizard::friendly_pad(SDL_Gamepad *pad, const std::string &value) const {
    if (value == "start")
        return "Start / Menu";
    if (value == "lefttrigger")
        return "Left trigger";
    if (value == "righttrigger")
        return "Right trigger";
    auto b = SDL_GetGamepadButtonFromString(value.c_str());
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

bool Wizard::conflicts(bool pad, SDL_JoystickID id, int candidate) const {
    for (int i = 0; i < 13; ++i) {
        if (i == binding_index)
            continue;
        std::istringstream names(pad ? gamepad_binding(id, i)
                                     : preferences.get("keyboard", binding_keys[i], keyboard_defaults[i]));
        for (std::string name; std::getline(names, name, ',');) {
            auto key = trim(name);
            int bound = pad ? pad_input(key) : int(SDL_GetScancodeFromName(key.c_str()));
            if (bound == candidate)
                return true;
        }
    }
    return false;
}

void Wizard::handle_event(const SDL_Event &e) {
    if (e.type == SDL_EVENT_QUIT ||
        (e.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED && e.window.windowID == SDL_GetWindowID(window))) {
        if (!dialog_open()) {
            quit_requested = true;
            progress.cancel = true;
        }
    }
    if (e.type == SDL_EVENT_DROP_FILE && e.drop.data && page == Page::Disc)
        dropped_paths.emplace_back(e.drop.data);
    if (e.type == SDL_EVENT_GAMEPAD_ADDED)
        open_controller(e.gdevice.which);
    if (e.type == SDL_EVENT_GAMEPAD_REMOVED) {
        auto it = controllers.find(e.gdevice.which);
        if (it != controllers.end()) {
            SDL_CloseGamepad(it->second);
            controllers.erase(it);
        }
    }
    if (page != Page::Controls)
        return;
    if (e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat) {
        auto sc = e.key.scancode;
        std::string key = SDL_GetScancodeName(sc);
        if (binding_index >= 0) {
            if (sc == SDL_SCANCODE_ESCAPE) {
                binding_index = -1;
                return;
            }
            if (binding_gamepad)
                return;
            if (key.empty() || key.find_first_of(",=;#") != key.npos) {
                feedback = "Choose a letter, number or function key.";
                return;
            }
            if (sc == SDL_SCANCODE_F11 || sc == SDL_SCANCODE_F12 || sc == SDL_SCANCODE_AC_BACK) {
                feedback = "The game uses that key for a shortcut. Choose a different key.";
                return;
            }
            if (conflicts(false, 0, sc)) {
                feedback = "That key already drives another action. Choose a different key.";
                return;
            }
            preferences.set("keyboard", binding_keys[binding_index], key);
            binding_index = -1;
            feedback = "Key saved for this setup.";
        } else if (!key.empty())
            feedback = "Keyboard detected  /  " + key;
    } else if (e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN || e.type == SDL_EVENT_GAMEPAD_AXIS_MOTION) {
        bool axis = e.type == SDL_EVENT_GAMEPAD_AXIS_MOTION;
        auto it = controllers.find(axis ? e.gaxis.which : e.gbutton.which);
        if (it == controllers.end())
            return;
        const char *b;
        if (axis) {
            if (e.gaxis.axis != SDL_GAMEPAD_AXIS_LEFT_TRIGGER &&
                e.gaxis.axis != SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) {
                if (std::abs(int(e.gaxis.value)) > 23000)
                    feedback = "Controller stick detected";
                return;
            }
            int index = e.gaxis.axis == SDL_GAMEPAD_AXIS_RIGHT_TRIGGER;
            if (binding_index >= 0 && binding_gamepad && it == controllers.begin()) {
                if (e.gaxis.value < 8000)
                    trigger_ready[index] = true;
                if (!trigger_ready[index])
                    return;
            }
            if (e.gaxis.value <= 16384)
                return;
            b = index ? "righttrigger" : "lefttrigger";
        } else {
            b = SDL_GetGamepadStringForButton(SDL_GamepadButton(e.gbutton.button));
        }
        if (!b)
            return;
        if (binding_index >= 0 && binding_gamepad) {
            if (it != controllers.begin()) {
                feedback = "Use the first controller listed.";
                return;
            }
            int input = pad_input(b);
            if (input == SDL_GAMEPAD_BUTTON_BACK || input == SDL_GAMEPAD_BUTTON_GUIDE) {
                feedback = "That button opens the pause menu. Choose another.";
                return;
            }
            if (conflicts(true, it->first, input)) {
                feedback = "That button already drives another action. Choose a different button.";
                return;
            }
            preferences.set(pad_section(it->first), binding_keys[binding_index], b);
            binding_index = -1;
        }
        feedback = std::string(SDL_GetGamepadName(it->second)) + "  /  " + friendly_pad(it->second, b);
    }
}

} // namespace setup
