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

static std::string binding_list(const std::vector<int>& list, bool pad, bool display) {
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
    auto target = bindings(selected_row, controller);
    const auto profile = section(controller);
    if (mode == Mode::Swap) {
        auto source = bindings(conflicting_action, controller);
        auto it = std::find(source.begin(), source.end(), proposed_binding);
        if (it == source.end()) {
            mode = Mode::Browse;
            return;
        }
        if (target.empty() || std::find(source.begin(), source.end(), target.front()) != source.end())
            source.erase(it);
        else
            *it = target.front();
        next.set(profile, actions[conflicting_action].key, binding_list(source, controller, false));
    }
    if (target.empty())
        target.push_back(proposed_binding);
    else
        target.front() = proposed_binding;
    next.set(profile, actions[selected_row].key, binding_list(target, controller, false));
    store(std::move(next));
}

static void accept_input(int value) {
    auto current = bindings(selected_row, controller);
    if (std::find(current.begin(), current.end(), value) != current.end()) {
        mode = Mode::Browse;
        notice = "Already assigned.";
        return;
    }
    proposed_binding = value;
    conflicting_action = -1;
    for (int i = 0; i < count; ++i) {
        if (i == selected_row) continue;
        auto list = bindings(i, controller);
        if (std::find(list.begin(), list.end(), value) == list.end()) continue;
        if (conflicting_action >= 0) {
            notice = "Several actions use that input. Choose another.";
            return;
        }
        conflicting_action = i;
    }
    if (conflicting_action >= 0) {
        mode = Mode::Swap;
        confirm_change = true;
    } else
        assign();
}
