#pragma once

#include "next_extend_location.h"
#include <algorithm>
#include <array>

namespace terra_hud {
// Native HUD tile coordinates, before 4:3/aspect projection. The stock score
// and HI-SCORE occupy the first two rows; the credits occupy the bottom band.
inline constexpr int top_safe_row = 24;
inline constexpr int footer_reserve = 16;
inline constexpr int credits_safe_width = 80; // 10 central native glyphs, including count.
inline constexpr int glyph_height = 8;
inline constexpr int side_margin(int width) { return std::max(4, (width - 304) / 2); }

struct Point { int x, y; };
inline constexpr Point extend_origin(terra_extend::Position position, int width, int height, int text_width,
                                     int bottom_width = credits_safe_width, int top_width = 0) {
    using terra_extend::Position;
    if (position == Position::TopCenter) return {(width - text_width) / 2, top_safe_row};
    const int margin = side_margin(width);
    if (position == Position::TopRight) {
        const int left = width - margin - text_width;
        // Align with the first native score row when clear of the HI-SCORE heading.
        if (left >= width / 2 + 32) return {left, 0};
        return {left, top_safe_row + (left < (width + top_width) / 2 ? glyph_height : 0)};
    }
    if (position == Position::BottomCenter) return {(width - text_width) / 2, height - footer_reserve};
    const int side_space = (width - bottom_width) / 2 - margin;
    // EXT + a ten-digit threshold fits each 320/352-column native footer.
    // For an exceptionally narrow scanout, retain the whole value one row up.
    const int footer = text_width <= side_space ? footer_reserve : footer_reserve + glyph_height;
    return {position == Position::BottomRight ? width - margin - text_width : margin, height - footer};
}

using Position = terra_extend::Position;
enum class Item { Credits, Rank, Extend, Fps };
inline constexpr char credits_key[] = "credits_position";
inline constexpr char p2_key[] = "p2_prompt_position";
inline constexpr Position default_credits = Position::BottomCenter;
inline constexpr Position default_p2 = Position::TopRight;
inline constexpr Position p2_position(std::string_view value) {
    return value == "off" ? Position::Off : default_p2;
}
inline constexpr Position rank_position(terra_rank::Display display, terra_rank::Location location) {
    if (display == terra_rank::Display::Off) return Position::Off;
    switch (location) {
    case terra_rank::BottomLeft: return Position::BottomLeft;
    case terra_rank::BottomRight: return Position::BottomRight;
    case terra_rank::TopCenter: return Position::TopCenter;
    case terra_rank::BottomCenter: return Position::BottomCenter;
    case terra_rank::TopRight: return Position::TopRight;
    }
    return Position::Off;
}

struct Layout {
    Position credits = default_credits, rank = Position::Off, extend = Position::Off, fps = Position::Off;
    Position prompt = default_p2;
    bool playing_p2 = false;
    constexpr bool reserved(Position at) const {
        return at == Position::TopRight && (playing_p2 || prompt != Position::Off);
    }
    constexpr auto wanted() const { return std::array{credits,rank,extend,fps}; }
    constexpr auto effective() const {
        auto resolved = wanted();
        for (unsigned i = 0; i < resolved.size(); ++i) {
            if (resolved[i] == Position::Off) continue;
            if (reserved(resolved[i])) { resolved[i] = Position::Off; continue; }
            for (unsigned j = 0; j < i; ++j)
                if (resolved[j] == resolved[i]) { resolved[i] = Position::Off; break; }
        }
        return resolved;
    }
    constexpr Position visible(Item item) const { return effective()[unsigned(item)]; }
    // Check only effective readouts. Off or imported conflicting choices
    // never reserve space; changing another item must not rewrite their INI.
    constexpr bool blocked(Item item, Position at) const {
        if (at == Position::Off) return false;
        if (reserved(at)) return true;
        const auto used = effective();
        for (unsigned i = 0; i < used.size(); ++i)
            if (i != unsigned(item) && used[i] == at) return true;
        return false;
    }
    constexpr int center_width(Position position) const {
        const auto used=effective();
        // Conservative native glyph footprints for the items whose contents
        // change during play. Keep the default stock Credits behavior.
        constexpr int widths[] = {80,104,112,72};
        for (unsigned i=0; i<used.size(); ++i)
            if (used[i]==position) return widths[i];
        return 0;
    }
    constexpr bool prompt_blocked() const {
        if (prompt == Position::TopRight || playing_p2) return false;
        const auto used = effective();
        for (const auto at : used) if (at == Position::TopRight) return true;
        return false;
    }
};
}
