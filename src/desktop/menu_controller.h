#pragma once
#include <SDL3/SDL.h>
#include <array>
#include <cstdlib>

namespace terra_menu_input {
struct Direction {
    int x{}, y{};
    explicit operator bool() const { return x || y; }
};

inline Direction dpad(Uint8 button) {
    return {(button == SDL_GAMEPAD_BUTTON_DPAD_RIGHT) - (button == SDL_GAMEPAD_BUTTON_DPAD_LEFT),
            (button == SDL_GAMEPAD_BUTTON_DPAD_DOWN) - (button == SDL_GAMEPAD_BUTTON_DPAD_UP)};
}

// Separate press/release thresholds keep stick drift from taking focus from the mouse.
struct Axes {
    std::array<int, SDL_GAMEPAD_AXIS_COUNT> held{};
    int navigation_axis = -1;

    bool update(int axis, int value) {
        if (axis < 0 || axis >= SDL_GAMEPAD_AXIS_COUNT) return false;
        const int previous = held[axis];
        const int sign = (value > 0) - (value < 0);
        const bool trigger = axis == SDL_GAMEPAD_AXIS_LEFT_TRIGGER || axis == SDL_GAMEPAD_AXIS_RIGHT_TRIGGER;
        if (std::abs(value) > (trigger ? 16384 : 20000)) held[axis] = sign;
        else if (std::abs(value) < 8000 || sign != previous) held[axis] = 0;
        return previous != held[axis];
    }
};

struct Repeat {
    SDL_JoystickID owner{};
    int control{};
    Direction direction{};
    Uint64 next{};

    void start(SDL_JoystickID pad, int source, Direction step, Uint64 now) {
        owner = pad;
        control = source;
        direction = step;
        next = now + 350;
    }
    void release(SDL_JoystickID pad, int source) {
        if (owner == pad && control == source) *this = {};
    }
    Direction tick(Uint64 now) {
        if (!owner || now < next) return {};
        next = now + 100; // At most one step after a delayed frame.
        return direction;
    }
};
}
