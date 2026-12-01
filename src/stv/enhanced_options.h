#pragma once

namespace enhanced {
struct Option { const char* key; const char* label; bool initial; };
inline constexpr Option options[] = {
    {"enhanced_bonus_step", "Advance bomb bonuses one step per pickup", true},
    {"enhanced_bonus_cap", "Cap bomb bonuses at 32,000 points", true},
    {"enhanced_bomb_stock", "Stockpile bombs beyond seven", true},
    {"enhanced_saturn_music", "Saturn soundtrack mix", false},
    {"enhanced_saturn_bullets", "Saturn bullet graphics", false},
};
}
