// QA fixture for the desktop controls. Feed actual SDL virtual joystick state
// into the game's event loop, including while its simulation is paused.
#define _GNU_SOURCE
#include <SDL3/SDL.h>
#include <dlfcn.h>
#include <fcntl.h>
#include <stdlib.h>
#include <unistd.h>

#ifdef __APPLE__
static bool poll_with_controls(SDL_Event* event) {
    bool (*poll_event)(SDL_Event*) = SDL_PollEvent;
#else
bool SDL_PollEvent(SDL_Event* event) {
    static bool (*poll_event)(SDL_Event*);
    if (!poll_event) poll_event = dlsym(RTLD_NEXT, "SDL_PollEvent");
#endif
    static SDL_JoystickID id[2];
    static SDL_Joystick* joystick[2];
    static Uint32 buttons[2];
    static int commands = -1;
    if (commands == -1) commands = open(getenv("TERRA_QA_CONTROLLERS"), O_RDONLY | O_NONBLOCK);
    unsigned char msg[3];
    while (commands >= 0 && read(commands, msg, sizeof(msg)) == sizeof(msg)) {
        unsigned slot = msg[1], control = msg[2];
        if (slot > 1 && msg[0] != 'm') abort();
        switch (msg[0]) {
        case '+': {
            SDL_VirtualJoystickDesc d;
            SDL_INIT_INTERFACE(&d);
            d.type = SDL_JOYSTICK_TYPE_GAMEPAD;
            d.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
            buttons[slot] = 0;
            if (control) {
                // The lever and buttons exist, but neither stick can be clicked.
                buttons[slot] = ((Uint32)1 << SDL_GAMEPAD_BUTTON_COUNT) - 1;
                buttons[slot] &= ~(((Uint32)1 << SDL_GAMEPAD_BUTTON_LEFT_STICK) |
                                   ((Uint32)1 << SDL_GAMEPAD_BUTTON_RIGHT_STICK));
                d.button_mask = buttons[slot];
                d.nbuttons -= 2;
            }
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
        case 'D': {
            SDL_Event display = {0};
            display.type = SDL_EVENT_WINDOW_DISPLAY_CHANGED;
            SDL_PushEvent(&display);
            break;
        }
        case 'm': {
            // Test-only pointer click at a normalized position in the one game window.
            int count = 0, w = 0, h = 0;
            SDL_Window** windows = SDL_GetWindows(&count);
            if (count > 0 && SDL_GetWindowSize(windows[0], &w, &h)) {
                SDL_Event click = {0};
                click.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
                click.button.windowID = SDL_GetWindowID(windows[0]);
                click.button.button = SDL_BUTTON_LEFT;
                click.button.down = true;
                click.button.x = w * slot / 255.f;
                click.button.y = h * control / 255.f;
                SDL_PushEvent(&click);
            }
            SDL_free(windows);
            break;
        }
        case 'k': {
            SDL_Event key = {0};
            key.key.scancode = control;
            key.type = SDL_EVENT_KEY_DOWN;
            key.key.down = true;
            SDL_PushEvent(&key);
            key.type = SDL_EVENT_KEY_UP;
            key.key.down = false;
            SDL_PushEvent(&key);
            break;
        }
        case 'b':
        case 'u': {
            unsigned index = control;
            if (buttons[slot]) {
                const Uint32 bit = (Uint32)1 << control;
                if (!(buttons[slot] & bit)) break;
                index = 0;
                for (Uint32 n = buttons[slot] & (bit - 1); n; n &= n - 1) ++index;
            }
            SDL_SetJoystickVirtualButton(joystick[slot], index, msg[0] == 'b');
            break;
        }
        case 't':
            SDL_SetJoystickVirtualAxis(joystick[slot], SDL_GAMEPAD_AXIS_RIGHT_TRIGGER,
                                       control ? SDL_JOYSTICK_AXIS_MAX : SDL_JOYSTICK_AXIS_MIN);
            break;
        case 'h':
        case 'v':
            SDL_SetJoystickVirtualAxis(
                joystick[slot], msg[0] == 'h' ? SDL_GAMEPAD_AXIS_LEFTX : SDL_GAMEPAD_AXIS_LEFTY, (Sint8)control * 250);
            break;
        }
        SDL_UpdateJoysticks();
    }
    return poll_event(event);
}

#ifdef __APPLE__
__attribute__((used, section("__DATA,__interpose")))
static const struct { const void* replacement; const void* original; } hook = {poll_with_controls, SDL_PollEvent};
#endif
