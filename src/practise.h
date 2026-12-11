#pragma once
#include <cstdint>
#include "stv/enhanced.h"

namespace practise {
inline int max_bombs(bool extended = enhanced::extend_stock) { return extended ? 99 : 7; }
inline constexpr const char* ships[] = {"Toryu", "Shiden", "Hoga", "Obu"};
// S.O.Q.-025's 4,290,670-point clear (moving-025-juet-fields.csv.gz).
// Sample rank at tick 2 and at the estimated boss entrances in boss_progress().
inline constexpr int default_rank(int stage, bool boss) {
    constexpr int starts[] = {24, 60, 88, 120, 154, 190};
    constexpr int bosses[] = {36, 65, 97, 131, 160, 209};
    return (boss ? bosses : starts)[stage - 1];
}
struct Options {
    int stage = 1, ship = 0, rank = default_rank(stage, false), power = 0, bombs = 3, lives = 3;
    bool boss = false, repeat = true;
    void select_start(int new_stage, bool new_boss) {
        if (stage == new_stage && boss == new_boss) return;
        stage = new_stage;
        boss = new_boss;
        rank = default_rank(stage, boss);
    }
    bool valid(int bomb_limit = max_bombs()) const {
        return stage >= 1 && stage <= 6 && ship >= 0 && ship <= 4 && rank >= 0 && rank <= 255 &&
               power >= 0 && power <= 5 && bombs >= 0 && bombs <= bomb_limit && lives >= 1 && lives <= 10;
    }
};
enum class Phase { Off, Waiting, Loading, SeekingBoss, Playing };
inline Phase phase = Phase::Off;
inline bool boss_announced = false;
inline bool saved_point = false;
inline Options options;
inline bool launch_requested = false;
inline bool preparing() { return phase == Phase::Loading || phase == Phase::SeekingBoss; }
inline bool setting_up() { return phase == Phase::Waiting || preparing(); }
bool at_checkpoint_stage();
int current_ship();
float boss_progress();
bool start(Options options);
void cancel_wait();
uint16_t start_buttons();
}
