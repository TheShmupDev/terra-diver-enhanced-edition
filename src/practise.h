#pragma once
#include <cstdint>

namespace practise {
struct Options {
    int stage = 1, ship = 0, rank = 0, power = 0, bombs = 3, lives = 3;
    bool boss = false;
    bool valid() const {
        return stage >= 1 && stage <= 6 && ship >= 0 && ship <= 4 && rank >= 0 && rank <= 255 &&
               power >= 0 && power <= 5 && bombs >= 0 && bombs <= 7 && lives >= 1 && lives <= 10;
    }
};
enum class Phase { Off, Waiting, Loading, SeekingBoss, Playing };
inline Phase phase = Phase::Off;
inline bool boss_announced = false;
inline bool repeat_section = true;
inline bool preparing() { return phase == Phase::Loading || phase == Phase::SeekingBoss; }
void mark_section();
bool start(Options options);
void cancel_wait();
bool front_end();
uint16_t start_buttons();
}
