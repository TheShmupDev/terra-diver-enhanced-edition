#include "../src/desktop/hud_stock_text.h"
#include "../src/desktop/hud_slots.h"
#include <cassert>
#include <string>
using namespace terra_hud;
int main() {
    using terra_hud_stock::credits;
    using terra_hud_stock::player2_prompt;
    using terra_hud_stock::high_score_slot;
    // NBG3 plane A at each stage entrance, in order, in both editions.
    for (auto base : {0x72000, 0x42000, 0x5e000, 0x6e000, 0x72000, 0x72000})
        assert(terra_hud_stock::hud_tilemap(base));
    assert(!terra_hud_stock::hud_tilemap(0x62000)); // Boot screen
    assert(!terra_hud_stock::hud_tilemap(0x74000)); // Glyph data
    constexpr auto heading = "..  PLAYER-1  ..  HI-SCORE  ................";
    assert(high_score_slot(heading, "..  00000000....  03000000.....GAME OVER...."));
    assert(high_score_slot(heading, "..  00000000....  08950000PRESS START BUTTON"));
    assert(!high_score_slot(heading, "..  00000000....  03X00000.....GAME OVER...."));
    assert(!high_score_slot("..  PLAYER-1  ..  PLAYER-2  ................",
                            "..  00000000....  03000000.....GAME OVER...."));
    const auto digits = [](uint32_t score) {
        const auto cells = terra_hud_stock::score_digits(score);
        return std::string(cells.begin(), cells.end());
    };
    assert(!terra_hud_stock::score_digits(0)[0]);
    assert(digits(123400) == "  00123400");
    assert(digits(12345678) == "  12345678");
    assert(digits(UINT32_MAX) == "4294967295");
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
    terra_hud_stock::PatternRow patterns{};
    for (int i = 0; i < 12; ++i) patterns[30+i] = 0x109+i;
    const auto art = terra_hud_stock::player2_prompt_art(patterns);
    assert(art && art->first == 30 && art->count == 12);
    patterns[37] = 0;
    assert(!terra_hud_stock::player2_prompt_art(patterns));
    patterns.fill(0);
    for (int i = 0; i < 12; ++i) patterns[2+i] = 0x109+i;
    assert(!terra_hud_stock::player2_prompt_art(patterns));
    patterns.fill(0);
    for (int i = 0; i < 10; ++i) patterns[31+i] = 0xb7+i;
    const auto coins = terra_hud_stock::player2_prompt_art(patterns);
    assert(coins && coins->first == 31 && coins->count == 10);
    ++patterns[40];
    assert(!terra_hud_stock::player2_prompt_art(patterns));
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
