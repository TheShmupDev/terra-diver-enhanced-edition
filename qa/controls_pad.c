// Linux QA fixture for controls_menu.py. Feed actual SDL virtual joystick state
// into the game's event loop, including while its simulation is paused.
#define _GNU_SOURCE
#include <SDL3/SDL.h>
#include <dlfcn.h>
#include <fcntl.h>
#include <stdlib.h>
#include <unistd.h>

bool SDL_PollEvent(SDL_Event* event) {
    static bool (*poll_event)(SDL_Event*);
    static SDL_JoystickID id[2];
    static SDL_Joystick* joystick[2];
    static int commands = -1;
    if (!poll_event) poll_event = dlsym(RTLD_NEXT, "SDL_PollEvent");
    if (commands == -1) commands = open(getenv("TERRA_QA_CONTROLLERS"), O_RDONLY | O_NONBLOCK);
    unsigned char msg[3];
    while (commands >= 0 && read(commands, msg, sizeof(msg)) == sizeof(msg)) {
        unsigned slot = msg[1], control = msg[2];
        if (slot > 1) abort();
        switch (msg[0]) {
        case '+': {
            SDL_VirtualJoystickDesc d;
            SDL_INIT_INTERFACE(&d);
            d.type = SDL_JOYSTICK_TYPE_GAMEPAD;
            d.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
            d.naxes = SDL_GAMEPAD_AXIS_COUNT;
            d.vendor_id = 0xf01d;
            d.product_id = 1 + slot;
            d.name = slot ? "QA Arcade Pad" : "QA Flight Pad";
            id[slot] = SDL_AttachVirtualJoystick(&d);
            joystick[slot] = SDL_OpenJoystick(id[slot]);
            if (!joystick[slot]) abort();
            SDL_SetJoystickVirtualAxis(joystick[slot], SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, SDL_JOYSTICK_AXIS_MIN);
            break;
        }
        case '-':
            SDL_CloseJoystick(joystick[slot]);
            SDL_DetachVirtualJoystick(id[slot]);
            joystick[slot] = NULL;
            break;
        case 'b':
        case 'u':
            SDL_SetJoystickVirtualButton(joystick[slot], control, msg[0] == 'b');
            break;
        case 't':
            SDL_SetJoystickVirtualAxis(joystick[slot], SDL_GAMEPAD_AXIS_RIGHT_TRIGGER,
                                       control ? SDL_JOYSTICK_AXIS_MAX : SDL_JOYSTICK_AXIS_MIN);
            break;
        case 'h':
        case 'v':
            SDL_SetJoystickVirtualAxis(
                joystick[slot], msg[0] == 'h' ? SDL_GAMEPAD_AXIS_LEFTX : SDL_GAMEPAD_AXIS_LEFTY, control * 250);
            break;
        }
        SDL_UpdateJoysticks();
    }
    return poll_event(event);
}
