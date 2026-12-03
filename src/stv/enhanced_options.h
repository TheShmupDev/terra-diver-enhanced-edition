#pragma once

namespace enhanced {
enum class Section { BugFixes, Enhancements, Sound };
struct Option { const char* key; const char* label; bool initial; Section section; };
inline constexpr const char* music_mixes[] = {"ST-V Arcade", "Sega Saturn"};
inline constexpr Option soundtrack{"enhanced_saturn_music", "Soundtrack mix", true, Section::Sound};
inline constexpr Option options[] = {
    {"enhanced_bonus_step", "Fix skipped bomb bonuses", true, Section::BugFixes},
    {"enhanced_bonus_cap", "Limit bomb bonuses to 32,000 points", true, Section::BugFixes},
    {"enhanced_bomb_stock", "Carry more than seven bombs", true, Section::BugFixes},
    soundtrack,
    {"enhanced_saturn_bullets", "Saturn bullet graphics", false, Section::Enhancements},
};
}
