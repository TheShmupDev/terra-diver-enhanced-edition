#include "../src/desktop/fullscreen_cursor.h"
#include <cassert>
#include <initializer_list>
int main() {
    using namespace terra_cursor;
    Context base{true,true,true,true,true,false,false};
    assert(should_hide(base));
    for (auto feature : {&Context::fullscreen,&Context::focused,&Context::pointer_here,
                         &Context::available,&Context::gameplay}) {
        auto one = base; one.*feature = false;
        assert(!should_hide(one));
    }
    auto pause = base; pause.menu = true; assert(!should_hide(pause));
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
}
