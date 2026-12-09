#pragma once
#include <SDL3/SDL.h>

namespace terra_window {
struct ShortcutKey {
    bool held[2]{};

    static int index(SDL_Scancode key) {
        return key == SDL_SCANCODE_RETURN ? 0 : key == SDL_SCANCODE_KP_ENTER ? 1 : -1;
    }
    static bool is_alt(SDL_Keymod modifiers) {
        return (modifiers & SDL_KMOD_ALT) && !(modifiers & (SDL_KMOD_CTRL | SDL_KMOD_GUI | SDL_KMOD_SHIFT));
    }

    bool suppressed(SDL_Scancode key, SDL_Keymod modifiers) const {
        const int i = index(key);
        return i >= 0 && (held[i] || is_alt(modifiers));
    }

    template<class Toggle> bool consume(const SDL_Event& event, Toggle toggle) {
        if (event.type != SDL_EVENT_KEY_DOWN && event.type != SDL_EVENT_KEY_UP) return false;
        const int i = index(event.key.scancode);
        if (i < 0) return false;
        if (event.type == SDL_EVENT_KEY_UP) {
            const bool consumed = held[i];
            held[i] = false;
            return consumed;
        }
        if (held[i]) return true;
        if (!is_alt(event.key.mod)) return false;
        if (!event.key.repeat && !held[0] && !held[1]) {
            held[i] = true;
            toggle();
        } else {
            held[i] = true;  // Suppress repeats or the other Enter while holding the first.
        }
        return true;
    }

    void reset() { held[0] = held[1] = false; }
};
}
