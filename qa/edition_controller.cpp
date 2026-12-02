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

enum Case { default_version, saturn_only, dpad, third_edition, stick, reconnect, cancel };

bool check(Case scenario, std::string_view expected) {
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
        if (scenario == dpad || scenario == reconnect || scenario == third_edition)
            pad.press(SDL_GAMEPAD_BUTTON_DPAD_DOWN);
        if (scenario == third_edition) pad.press(SDL_GAMEPAD_BUTTON_DPAD_DOWN);
        if (scenario == stick) {
            SDL_SetJoystickVirtualAxis(pad.stick, SDL_GAMEPAD_AXIS_LEFTY, 25000);
            SDL_Delay(100);
            SDL_SetJoystickVirtualAxis(pad.stick, SDL_GAMEPAD_AXIS_LEFTY, 0);
            SDL_Delay(100);
        }
        pad.press(scenario == cancel ? SDL_GAMEPAD_BUTTON_EAST :
                  scenario == stick ? SDL_GAMEPAD_BUTTON_START : SDL_GAMEPAD_BUTTON_SOUTH);
    });
    std::string_view actual;
    std::vector<terra_edition::Edition> choices(std::begin(terra_edition::games), std::end(terra_edition::games));
    if (scenario == saturn_only) choices = {terra_edition::saturn};
    const int status = terra_edition::choose(choices, actual);
    input.join();
    SDL_RemoveTimer(timeout);
    std::printf("case %d status %d, selected '%s'\n", scenario, status, std::string(actual).c_str());
    return !expired.load() && status == 0 && actual == expected;
}
}

int main() {
    SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "dummy");
    SDL_SetHint(SDL_HINT_RENDER_DRIVER, "software");
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD)) return 1;
    const bool passed = check(default_version, "enhanced") && check(saturn_only, "saturn") && check(dpad, "stv") && check(third_edition, "saturn") &&
                        check(stick, "stv") && check(reconnect, "stv") && check(cancel, "");
    SDL_Quit();
    return passed ? 0 : 1;
}
