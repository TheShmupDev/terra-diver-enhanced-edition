#pragma once

namespace enhanced {
enum class Section { BugFixes, Enhancements };
struct Option { const char* key; const char* label; bool initial; Section section; };
inline constexpr Option options[] = {
    {"enhanced_bonus_step", "Advance bomb bonuses one step per pickup", true, Section::BugFixes},
    {"enhanced_bonus_cap", "Cap bomb bonuses at 32,000 points", true, Section::BugFixes},
    {"enhanced_bomb_stock", "Stockpile bombs beyond seven", true, Section::BugFixes},
    {"enhanced_saturn_music", "Saturn soundtrack mix", false, Section::Enhancements},
    {"enhanced_saturn_bullets", "Saturn bullet graphics", false, Section::Enhancements},
};
}
