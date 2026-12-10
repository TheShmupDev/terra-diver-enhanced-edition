#include "../src/desktop/hud_menu_sections.h"
#include <cstdlib>

static void check(bool v) { if (!v) std::abort(); }
int main() {
    using namespace terra_hud_menu;
    const auto section = [](int row) { return row < 3 ? Section::Rank : row == 3 ? Section::NextExtend : Section::Hitboxes; };
    const auto normal = visible_range(3, 6, 5, 400, 38, section);
    check(normal.first == 0 && normal.end == 6 && normal.body_height == 3 * heading_height + 6 * 38);
    const auto narrow_top = visible_range(0, 6, 0, 130, 38, section);
    const auto narrow_bottom = visible_range(0, 6, 5, 130, 38, section);
    check(narrow_top.first == 0 && narrow_top.end == 2);
    check(narrow_bottom.first == 4 && narrow_bottom.end == 6);
    const auto narrow_return = visible_range(narrow_bottom.first, 6, 0, 130, 38, section);
    check(narrow_return.first == 0 && narrow_return.end == 2);
    const auto tiny = visible_range(3, 6, 3, 61, 38, section);
    check(tiny.first == 3 && tiny.end == 4);
    check(visible_range(0, 0, 0, 1, 38, section).end == 0);
}
