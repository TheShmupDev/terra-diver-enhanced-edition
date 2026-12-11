// Restore only cursor visibility changed by this policy.
#pragma once
#include <cstdint>

namespace terra_cursor {
struct Context {
    bool fullscreen, focused, pointer_here, available, menu, ending;
    bool menu_revealed{};
};
constexpr bool should_hide(Context c) {
    return c.focused && c.pointer_here && c.available && !c.ending &&
           (c.menu ? !c.menu_revealed : c.fullscreen);
}
class PausePointer {
    bool menu{}, revealed{};
    std::uint64_t after{};
public:
    void sync(bool open, std::uint64_t now) {
        if (menu == open) return;
        menu = open;
        revealed = false;
        after = now;
    }
    void discard_through(std::uint64_t now) {
        if (now > after) after = now;
    }
    void controller_used(std::uint64_t timestamp) {
        revealed = false;
        discard_through(timestamp);
    }
    bool moved(std::uint64_t timestamp, bool physical_motion, bool inside_focused_window) {
        if (!menu || timestamp <= after || !physical_motion || !inside_focused_window) return false;
        revealed = true;
        return true;
    }
    bool visible() const { return revealed; }
};
class Visibility {
    bool owned = false;
public:
    template<class Visible, class Hide, class Show>
    void update(bool hide, Visible visible, Hide hide_cursor, Show show_cursor) {
        if (!hide) {
            if (owned && show_cursor()) owned = false;
        } else if (!owned && visible() && hide_cursor()) {
            owned = true;
        }
    }
};
// SDL may update its logical flag without applying a stationary Windows
// cursor. The native adapter only owns a cursor it actually replaced.
template<class Cursor>
class NativeVisibility {
    Cursor replaced{};
public:
    template<class Target, class Set>
    void update(bool hide, Cursor current, Target client_targeted, Set set) {
        if (!hide) {
            if (replaced && !current && client_targeted()) set(replaced);
            replaced = {};
        } else if (current && client_targeted()) {
            replaced = current;
            set(Cursor{});
        }
    }
};

}
