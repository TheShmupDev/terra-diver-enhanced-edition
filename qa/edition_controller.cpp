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

enum Case { default_version, dpad, stick, reconnect, cancel, toggle_ship, toggle_back };

bool check(Case scenario, std::string_view expected, const std::filesystem::path& profile) {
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
        if (scenario == toggle_ship || scenario == toggle_back) {
            pad.press(SDL_GAMEPAD_BUTTON_DPAD_DOWN);
            pad.press(SDL_GAMEPAD_BUTTON_DPAD_DOWN);
            pad.press(scenario == toggle_ship ? SDL_GAMEPAD_BUTTON_SOUTH : SDL_GAMEPAD_BUTTON_START);
            pad.press(SDL_GAMEPAD_BUTTON_DPAD_UP);
        }
        pad.press(scenario == cancel ? SDL_GAMEPAD_BUTTON_EAST :
                  scenario == stick ? SDL_GAMEPAD_BUTTON_START : SDL_GAMEPAD_BUTTON_SOUTH);
    });
    std::string_view actual;
    const int status = terra_edition::choose({terra_edition::saturn, terra_edition::stv}, actual, profile);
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
    auto profile = std::filesystem::temp_directory_path() / ("terra-chooser-" + std::to_string(SDL_GetPerformanceCounter()));
    std::filesystem::create_directory(profile);
    const bool passed = check(default_version, "saturn", profile) && check(dpad, "stv", profile) &&
                        check(stick, "stv", profile) && check(reconnect, "stv", profile) && check(cancel, "", profile) &&
                        check(toggle_ship, "stv-oubu", profile) && check(default_version, "saturn-oubu", profile) &&
                        check(toggle_back, "stv", profile) && check(default_version, "saturn", profile);
    std::filesystem::remove_all(profile);
    SDL_Quit();
    return passed ? 0 : 1;
}
