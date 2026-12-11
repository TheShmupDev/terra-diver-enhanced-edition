#pragma once

#include <algorithm>

namespace terra_hud_menu {
enum class Section { None, Rank, NextExtend, FPS, Hitboxes, PointDisplay, Credits, Player2, Saves, Settings, Extras, Session, Loadout };
inline constexpr const char* label(Section section) {
    switch (section) {
    case Section::Saves: return "Save states";
    case Section::Settings: return "Settings";
    case Section::Extras: return "Practice and scores";
    case Section::Session: return "Session";
    case Section::Loadout: return "Starting loadout";
    case Section::Rank: return "Rank";
    case Section::NextExtend: return "Next Extend";
    case Section::FPS: return "FPS counter";
    case Section::Hitboxes: return "Hitboxes";
    case Section::PointDisplay: return "Point Display";
    case Section::Credits: return "Credits";
    case Section::Player2: return "Player 2";
    default: return "";
    }
}
inline constexpr float heading_height = 23;
struct VisibleRange { int first, end; float body_height; };

// Headers are layout decorations, not controls. Focus indexes only the actual
// controls, even when the start of a section scrolls off the top.
template<class Lookup>
VisibleRange visible_range(int first, int count, int focus, float budget, float pitch, Lookup lookup) {
    auto measure = [&](int start) {
        VisibleRange range{start, start, 0};
        Section previous = Section::None;
        for (int i = start; i < count; ++i) {
            const auto current = lookup(i);
            const auto next = range.body_height + pitch + (current != Section::None && current != previous ? heading_height : 0);
            if (i != start && next > budget + .01f) break;
            range.end = i + 1;
            range.body_height = next;
            previous = current;
        }
        return range;
    };
    if (!count) return {0, 0, 0};
    const auto all = measure(0);
    if (all.end == count) return all;
    focus = std::clamp(focus, 0, count - 1);
    first = std::clamp(first, 0, focus);
    auto range = measure(first);
    while (range.end <= focus) range = measure(++first);
    return range;
}
}
