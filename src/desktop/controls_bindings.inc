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
    if (action >= guest_count) {
        const auto shortcut = action - guest_count;
        if (!pad) return keyboard_shortcuts[shortcut];
        if (const auto* p = selected()) return p->map.shortcuts[shortcut];
        return {};
    }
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

static std::string binding_list(const std::vector<int>& list, bool pad, bool display) {
    std::string result;
    for (int v : list) {
        if (!result.empty()) result += display ? " / " : ", ";
        result += name_of(v, pad, display);
    }
    return result;
}

static bool store(Settings next) {
    std::swap(next, g_settings);
    if (host_settings_save()) {
        host_rebind();
        notice.clear();
        return true;
    } else {
        std::swap(next, g_settings);
        notice = "Could not save. Your previous bindings are still active.";
    }
    return false;
}

static void accept_input(int value, bool pad) {
    if (pad && keyboard_only(selected_row)) {
        notice = "This cabinet switch uses the keyboard.";
        return;
    }
    controller = pad;
    terra_controls::Bindings before;
    for (int i = 0; i < count; ++i)
        before.push_back(bindings(i, pad));
    auto after = before;
    terra_controls::assign(after, selected_row, value);
    if (after != before) {
        Settings next = g_settings;
        const auto profile = section(pad);
        for (int i = 0; i < count; ++i)
            if (before[i] != after[i])
                next.set(profile, action_key(i, pad), binding_list(after[i], pad, false));
        if (!store(std::move(next))) return;
    }
    do { ++selected_row; } while (pad && selected_row < count && keyboard_only(selected_row));
    if (selected_row == count) selected_row = back_row;
    notice.clear();
}
