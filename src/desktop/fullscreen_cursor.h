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
}
