#include "../src/desktop/hud_slots.h"
#include <cstdlib>
using terra_extend::Position;
using terra_rank::Display;
using terra_rank::BottomLeft;
using terra_rank::BottomRight;
using terra_rank::TopCenter;
static void check(bool value) { if (!value) std::abort(); }
int main() {
    using namespace terra_extend;
    check(position_from_setting("", true, Display::Both, BottomLeft) == Position::BottomRight);
    check(position_from_setting("legacy", true, Display::Graph, BottomRight) == Position::BottomLeft);
    check(position_from_setting("legacy", true, Display::Off, BottomRight) == Position::BottomRight);
    check(position_from_setting("legacy", false, Display::Both, BottomRight) == Position::Off);
    check(position_from_setting("off", true, Display::Both, BottomRight) == Position::Off);
    check(position_from_setting("bottom-right", false, Display::Both, BottomRight) == Position::BottomRight);
    check(effective_position(Position::BottomRight, Display::Both, BottomRight) == Position::Off);
    check(effective_position(Position::BottomRight, Display::Off, BottomRight) == Position::BottomRight);
    check(effective_position(Position::TopCenter, Display::Number, TopCenter) == Position::Off);
    check(effective_position(Position::BottomLeft, Display::Graph, BottomLeft) == Position::Off);
    check(terra_hud::extend_origin(Position::TopRight, 352, 224, 112).y == 0);
    check(terra_hud::extend_origin(Position::TopRight, 256, 224, 112, 0, 104).y == 32);
    check(terra_hud::extend_origin(Position::TopCenter, 320, 224, 136).y == 24);
    check(terra_hud::extend_origin(Position::BottomRight, 352, 224, 112).x == 216);
    check(terra_hud::extend_origin(Position::BottomLeft, 352, 224, 112).y == 208);
    check(terra_hud::extend_origin(Position::BottomLeft, 320, 224, 112).x + 112 == 120);
    check(terra_hud::extend_origin(Position::BottomRight, 320, 224, 112).x == 200);
    check(terra_hud::extend_origin(Position::BottomRight, 256, 224, 112).y == 200);
}
