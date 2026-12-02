#pragma once

namespace enhanced {
enum class Section { BugFixes, Enhancements };
struct Option { const char* key; const char* label; bool initial; Section section; };
inline constexpr Option options[] = {
    {"enhanced_bonus_step", "Fix skipped bomb bonuses", true, Section::BugFixes},
    {"enhanced_bonus_cap", "Limit bomb bonuses to 32,000 points", true, Section::BugFixes},
    {"enhanced_bomb_stock", "Carry more than seven bombs", true, Section::BugFixes},
    {"enhanced_saturn_music", "Use Saturn music mix", true, Section::Enhancements},
    {"enhanced_saturn_bullets", "Saturn bullet graphics", false, Section::Enhancements},
};
}
