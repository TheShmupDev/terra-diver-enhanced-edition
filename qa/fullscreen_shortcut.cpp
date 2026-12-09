#include "../src/desktop/fullscreen_shortcut.h"
#include <cassert>
int main() {
    terra_window::ShortcutKey key;
    unsigned calls=0;
    auto hit=[&] { ++calls; };
    auto event=[&](Uint32 type, SDL_Scancode sc, SDL_Keymod mod, bool repeat=false) {
        SDL_Event e{};
        e.type=type; e.key.scancode=sc; e.key.mod=mod; e.key.repeat=repeat;
        return key.consume(e,hit);
    };
    assert(!event(SDL_EVENT_KEY_DOWN,SDL_SCANCODE_RETURN,SDL_KMOD_NONE));
    assert(!event(SDL_EVENT_KEY_DOWN,SDL_SCANCODE_RETURN,SDL_Keymod(SDL_KMOD_RALT|SDL_KMOD_LCTRL)));
    assert(event(SDL_EVENT_KEY_DOWN,SDL_SCANCODE_RETURN,SDL_KMOD_LALT));
    assert(key.suppressed(SDL_SCANCODE_RETURN,SDL_KMOD_NONE)); // Released Alt before Enter.
    assert(event(SDL_EVENT_KEY_DOWN,SDL_SCANCODE_RETURN,SDL_KMOD_NONE,true));
    assert(event(SDL_EVENT_KEY_DOWN,SDL_SCANCODE_KP_ENTER,SDL_KMOD_LALT));
    assert(event(SDL_EVENT_KEY_UP,SDL_SCANCODE_RETURN,SDL_KMOD_NONE));
    assert(event(SDL_EVENT_KEY_UP,SDL_SCANCODE_KP_ENTER,SDL_KMOD_NONE));
    assert(!key.suppressed(SDL_SCANCODE_RETURN,SDL_KMOD_NONE) && calls==1);
    assert(event(SDL_EVENT_KEY_DOWN,SDL_SCANCODE_KP_ENTER,SDL_KMOD_RALT));
    key.reset();
    assert(!key.suppressed(SDL_SCANCODE_KP_ENTER,SDL_KMOD_NONE) && calls==2);
    assert(event(SDL_EVENT_KEY_DOWN,SDL_SCANCODE_RETURN,SDL_KMOD_RALT,true));
    assert(event(SDL_EVENT_KEY_UP,SDL_SCANCODE_RETURN,SDL_KMOD_RALT));
    assert(calls==2);
}
