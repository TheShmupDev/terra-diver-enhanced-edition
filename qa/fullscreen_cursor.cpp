#include "../src/desktop/fullscreen_cursor.h"
#include <cassert>
#include <initializer_list>
int main() {
    using namespace terra_cursor;
    Context base{true,true,true,true,false,false};
    assert(should_hide(base));
    for (auto feature : {&Context::fullscreen,&Context::focused,&Context::pointer_here,
                         &Context::available}) {
        auto one = base; one.*feature = false;
        assert(!should_hide(one));
    }
    auto pause = base; pause.menu = true; assert(should_hide(pause));
    pause.fullscreen = false; assert(should_hide(pause));
    pause.menu_revealed = true; assert(!should_hide(pause));
    pause.menu_revealed = false; pause.focused = false; assert(!should_hide(pause));
    PausePointer mouse;
    mouse.sync(true, 100);
    mouse.moved(100, true, true); assert(!mouse.visible());
    mouse.moved(101, false, true); assert(!mouse.visible());
    mouse.moved(101, true, false); assert(!mouse.visible());
    mouse.discard_through(110);
    mouse.moved(109, true, true); assert(!mouse.visible());
    mouse.moved(111, true, true); assert(mouse.visible());
    mouse.sync(true, 112); assert(mouse.visible()); // Navigate a child menu.
    mouse.discard_through(115); assert(mouse.visible()); // Alt-tab does not clear intent.
    mouse.controller_used(116); assert(!mouse.visible());
    mouse.moved(115, true, true); assert(!mouse.visible());
    mouse.moved(117, true, true); assert(mouse.visible());
    mouse.sync(false, 118); assert(!mouse.visible());
    mouse.sync(true, 120); assert(!mouse.visible());
    auto closing = base; closing.ending = true; assert(!should_hide(closing));
    Visibility cursor;
    int hides = 0, shows = 0;
    bool visible = true, can_show = true, can_hide = true;
    auto update = [&](bool hide) {
        cursor.update(hide,[&] { return visible; },[&] {
            ++hides; if (can_hide) visible = false; return can_hide;
        },[&] {
            ++shows; if (can_show) visible = true; return can_show;
        });
    };
    update(false); assert(!hides && !shows);
    update(true); update(true); assert(!visible && hides == 1);
    can_show = false; update(false); assert(!visible && shows == 1);
    can_show = true; update(false); update(false); assert(visible && shows == 2);
    can_hide = false; update(true); update(false); assert(visible && hides == 2 && shows == 2);
    visible = false; can_hide = true; update(true); update(false);
    assert(!visible && hides == 2 && shows == 2); // An independently-hidden cursor is not ours.
    NativeVisibility<unsigned> native;
    unsigned cursor_handle = 12;
    bool on_game = true;
    auto native_update = [&](bool hidden) {
        native.update(hidden, cursor_handle, [&] { return on_game; },
                      [&](unsigned change) { cursor_handle = change; });
    };
    // SDL said "hidden", but its backend left the stationary cursor visible.
    native_update(true);
    assert(cursor_handle == 0);
    native_update(false); // Real mouse motion restores the exact cursor.
    assert(cursor_handle == 12);
    native_update(true); // Esc closes pause with no motion event.
    assert(cursor_handle == 0);
    cursor_handle = 19; on_game = false;
    native_update(true);
    native_update(false); // Never set/hide a cursor over another app.
    assert(cursor_handle == 19);
    on_game = true;
    native_update(true);
    cursor_handle = 20; // SDL restored a cursor first, don't overwrite it.
    native_update(false);
    assert(cursor_handle == 20);

}
