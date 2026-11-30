// Exercise the startup chooser with SDL virtual gamepads and no physical display.
#include "stv/chooser.h"
#include <thread>
#include <atomic>

namespace {
struct Pad {
    SDL_JoystickID id;
    SDL_Joystick* stick;
    Pad() {
        SDL_VirtualJoystickDesc desc;
        SDL_INIT_INTERFACE(&desc);
        desc.name = "Edition chooser QA";
        desc.type = SDL_JOYSTICK_TYPE_GAMEPAD;
        desc.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
        desc.naxes = SDL_GAMEPAD_AXIS_COUNT;
        id = SDL_AttachVirtualJoystick(&desc);
        stick = SDL_OpenJoystick(id);
    }
    ~Pad() {
        SDL_CloseJoystick(stick);
        SDL_DetachVirtualJoystick(id);
    }
    void press(SDL_GamepadButton button) {
        SDL_SetJoystickVirtualButton(stick, button, true);
        SDL_Delay(100);
        SDL_SetJoystickVirtualButton(stick, button, false);
        SDL_Delay(100);
    }
};

enum Case { default_version, dpad, stick, reconnect, cancel };

bool check(Case scenario, int expected) {
    std::atomic_bool expired{false};
    // A failed input must end the test even if no option was activated.
    auto timeout = SDL_AddTimer(5000, [](void* flag, SDL_TimerID, Uint32) -> Uint32 {
        SDL_Event event{};
        event.type = SDL_EVENT_QUIT;
        static_cast<std::atomic_bool*>(flag)->store(true);
        SDL_PushEvent(&event);
        return 0;
    }, &expired);
    std::thread input([&] {
        SDL_Delay(250);
        if (scenario == reconnect) {
            Pad first;
            SDL_Delay(160);
        }
        Pad pad;
        SDL_Delay(200);
        if (scenario == dpad || scenario == reconnect) pad.press(SDL_GAMEPAD_BUTTON_DPAD_DOWN);
        if (scenario == stick) {
            SDL_SetJoystickVirtualAxis(pad.stick, SDL_GAMEPAD_AXIS_LEFTY, 25000);
            SDL_Delay(100);
            SDL_SetJoystickVirtualAxis(pad.stick, SDL_GAMEPAD_AXIS_LEFTY, 0);
            SDL_Delay(100);
        }
        pad.press(scenario == cancel ? SDL_GAMEPAD_BUTTON_EAST :
                  scenario == stick ? SDL_GAMEPAD_BUTTON_START : SDL_GAMEPAD_BUTTON_SOUTH);
    });
    const int actual = terra_edition::choose(terra_edition::desktop, std::size(terra_edition::desktop));
    input.join();
    SDL_RemoveTimer(timeout);
    std::printf("case %d expected %d, selected %d\n", scenario, expected, actual);
    return !expired.load() && actual == expected;
}
}

int main() {
    SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "dummy");
    SDL_SetHint(SDL_HINT_RENDER_DRIVER, "software");
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD)) return 1;
    const bool passed = check(default_version, 0) && check(dpad, 1) && check(stick, 1) &&
                        check(reconnect, 1) && check(cancel, -1);
    SDL_Quit();
    return passed ? 0 : 1;
}
