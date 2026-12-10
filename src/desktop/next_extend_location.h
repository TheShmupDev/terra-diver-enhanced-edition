#pragma once

#include "rank_location.h"

namespace terra_extend {
enum class Position { Off, TopCenter, BottomLeft, BottomRight, BottomCenter, TopRight };
inline constexpr const char* position_key = "next_extend_location";
inline constexpr const char* legacy_position = "legacy";
inline constexpr const char* position_values[] = {"off", "top-center", "bottom-left", "bottom-right", "bottom-center", "top-right"};
inline constexpr const char* position_names[] = {"Off", "Top center", "Bottom left", "Bottom right", "Bottom center", "Top right"};
inline constexpr int position_count = sizeof position_values / sizeof position_values[0];
inline constexpr Position configured(std::string_view value, Position fallback = Position::Off) {
    for (int i = 0; i < position_count; ++i)
        if (value == position_values[i]) return Position(i);
    return fallback;
}
inline constexpr char conflict_help[] = "Rank HUD uses that position. Choose a different slot.";

inline constexpr bool slot_blocked(Position extend, terra_rank::Display rank, terra_rank::Location at) {
    if (extend == Position::Off || rank == terra_rank::Display::Off) return false;
    switch (at) {
    case terra_rank::TopCenter: return extend == Position::TopCenter;
    case terra_rank::BottomLeft: return extend == Position::BottomLeft;
    case terra_rank::BottomRight: return extend == Position::BottomRight;
    case terra_rank::BottomCenter: return extend == Position::BottomCenter;
    case terra_rank::TopRight: return extend == Position::TopRight;
    }
    return false;
}

inline constexpr Position position_from_setting(std::string_view value, bool legacy_on,
                                                terra_rank::Display rank, terra_rank::Location at) {
    for (int i = 0; i < position_count; ++i)
        if (value == position_values[i]) return Position(i);
    if (!legacy_on) return Position::Off;
    // The old boolean occupied bottom center. Prefer the closest right-side
    // slot, or the mirrored side when the active Rank HUD already uses it.
    return slot_blocked(Position::BottomRight, rank, at) ? Position::BottomLeft : Position::BottomRight;
}

inline constexpr Position effective_position(Position extend, terra_rank::Display rank, terra_rank::Location at) {
    return slot_blocked(extend, rank, at) ? Position::Off : extend;
}
} // namespace terra_extend
