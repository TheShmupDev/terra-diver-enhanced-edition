#pragma once
#include <string_view>

namespace terra_scoring {
inline constexpr bool initial = false;
inline constexpr char key[] = "scoring_fixes";
inline constexpr char unspecified[] = "auto";
inline constexpr char label[] = "Bomb scoring bugs";
inline constexpr char label_ja[] = "ボムの得点バグ";
inline constexpr const char* names[] = {"Original", "Fixed"};
inline constexpr char help[] = "Restores the skipped bomb bonus steps, caps each bonus at 32,000, and lets you carry more than seven bombs.";
struct Selection {
    bool fixed;
    bool legacy_partial;
};

// Aggregate choices are authoritative. Former separate opt-outs are kept on
// disk but never interpreted as Fixed, or applied independently to new credits.
inline constexpr Selection from_settings(std::string_view aggregate, std::string_view step,
                                         std::string_view cap, std::string_view stock) {
    if (aggregate == "true") return {true, false};
    if (aggregate == "false") return {false, false};
    const int disabled = int(step == "false") + int(cap == "false") + int(stock == "false");
    return {disabled == 0 && initial, disabled > 0 && disabled < 3};
}

template<typename Settings>
inline Selection configured(const Settings& settings) {
    return from_settings(settings.get("game", key), settings.get("game", "enhanced_bonus_step"),
                         settings.get("game", "enhanced_bonus_cap"), settings.get("game", "enhanced_bomb_stock"));
}
}
