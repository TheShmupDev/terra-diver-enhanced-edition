// Restore only cursor visibility changed by this policy.
#pragma once

namespace terra_cursor {
struct Context {
    bool fullscreen, focused, pointer_here, available, gameplay, menu, ending;
};
constexpr bool should_hide(Context c) {
    return c.fullscreen && c.focused && c.pointer_here && c.available &&
           c.gameplay && !c.menu && !c.ending;
}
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
