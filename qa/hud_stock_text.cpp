#include "../src/desktop/hud_stock_text.h"
#include "../src/desktop/hud_slots.h"
#include <cassert>
using namespace terra_hud;
int main() {
    using terra_hud_stock::credits;
    using terra_hud_stock::player2_prompt;
    // Non-atlas cells are represented as zero, not looked at as characters.
    assert(credits("               ___CREDIT 0                  ") == std::nullopt); // not a standalone stock word
    assert(credits("                  CREDIT 0                  ")->count == 8);
    assert(credits("                 CREDITS 5                  ")->count == 9);
    assert(credits("                  CREDIT 25                 ")->count == 9);
    assert(!credits("                      CREDIT HIGH SCORE     "));
    assert(!credits("         CREDIT 5                           "));
    assert(!credits("               CREDITS 2379                 "));
    assert(player2_prompt("     00000000      03000000     GAME OVER    ")->count == 9);
    assert(player2_prompt("     00000000      03000000   PRESS START   ")->count == 11);
    assert(player2_prompt("     00000000   03000000  PRESS START BUTTON")->count == 18);
    assert(player2_prompt("..................03000000PRESS START BUTTON")->first == 26);
    assert(!player2_prompt("..................XX000000PRESS START BUTTON"));
    assert(!player2_prompt("     GAME OVER      03000000     00000000    "));
    assert(!player2_prompt("     00000000      03000000    GAME OVERX   "));
    Layout l;
    assert(l.visible(Item::Credits) == Position::BottomCenter);
    assert(l.blocked(Item::Fps, Position::BottomCenter) && l.blocked(Item::Rank, Position::TopRight));
    l.credits = Position::Off;
    l.prompt = Position::Off;
    assert(!l.blocked(Item::Fps, Position::BottomCenter) && !l.blocked(Item::Rank, Position::TopRight));
    l.extend = Position::TopRight;
    l.fps = Position::TopRight;
    assert(l.visible(Item::Extend) == Position::TopRight && l.visible(Item::Fps) == Position::Off);
    assert(l.prompt_blocked());
    l.playing_p2 = true;
    assert(l.visible(Item::Extend) == Position::Off && l.extend == Position::TopRight);
    l.playing_p2 = false;
    assert(l.visible(Item::Extend) == Position::TopRight);
    assert(extend_origin(Position::BottomCenter,352,224,64).x==144);
    assert(extend_origin(Position::BottomCenter,352,224,64).y==208);
}
