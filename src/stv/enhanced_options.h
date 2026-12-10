#pragma once
#include "enhanced.h"

namespace enhanced {
enum class Section { BugFixes, Enhancements, Sound };
struct Option { const char* key; const char* label; bool initial; Section section; };
inline constexpr const char* music_mixes[] = {"Arcade", "Sega Saturn"};
inline constexpr Option soundtrack{"enhanced_saturn_music", "Soundtrack mix", true, Section::Sound};
inline constexpr Option arcade_soundtrack{"arcade_saturn_music", "Arcade soundtrack mix", true, Section::Sound};
inline constexpr const char* arcade_soundtrack_help = "Changes the volume balance of music already in the Arcade ROM. No Saturn disc needed.";
inline constexpr Option arcade_bullets{"arcade_saturn_bullets", "Saturn bullet graphics", false, Section::Enhancements};
inline constexpr const char* setting_key(const Option& option, bool enhanced) {
    if (!enhanced || unified_arcade) {
        if (option.section == Section::Sound) return arcade_soundtrack.key;
        if (option.section == Section::Enhancements) return arcade_bullets.key;
    }
    return option.key;
}
inline constexpr Option options[] = {
    {"enhanced_bonus_step", "Fix skipped bomb bonuses", true, Section::BugFixes},
    {"enhanced_bonus_cap", "Limit bomb bonuses to 32,000 points", true, Section::BugFixes},
    {"enhanced_bomb_stock", "Carry more than seven bombs", true, Section::BugFixes},
    soundtrack,
    {"enhanced_saturn_bullets", "Saturn bullet graphics", false, Section::Enhancements},
};
}
