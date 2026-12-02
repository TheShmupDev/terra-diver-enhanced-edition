#pragma once
#include <algorithm>
#include <cstdint>
#include <vector>
#include <string>
#include <string_view>

namespace score_notice {
// Stable tags travel with each message from the launcher to the running game.
enum class Icon : char { None = 0, Pending = 'Q', Upload = 'U', Place = 'P', Gain = 'G', Retry = 'R', Unranked = 'I', Error = 'E' };

inline constexpr int display_seconds(Icon icon) {
    return icon == Icon::Upload ? 6 : 12;
}

struct Notice {
    Icon icon = Icon::None;
    std::string text;
};

inline Notice pending(uint32_t points) {
    std::string score = std::to_string(points);
    for (int i = int(score.size()) - 3; i > 0; i -= 3) score.insert(size_t(i), ",");
    return {Icon::Pending, score + " points"};
}

inline std::string_view pending_points(std::string_view text) {
    // Earlier launchers appended a verification sentence after the points.
    const auto end = text.find(" points");
    if (end == text.npos || !end || text.substr(0, end).find_first_not_of("0123456789,") != text.npos) return {};
    return text.substr(0, end);
}

// Keep the unit and its punctuation with each highlighted number.
template<class Draw> inline void colored_numbers(std::string_view text, Draw draw) {
    while (!text.empty()) {
        const auto start = text.find_first_of("0123456789");
        if (start == text.npos) { draw(text, false); return; }
        const size_t from = start && text[start - 1] == '#' ? start - 1 : start;
        if (from) draw(text.substr(0, from), false);
        size_t end = start + 1;
        while (end < text.size() && ((text[end] >= '0' && text[end] <= '9') ||
               (text[end] == ',' && end + 1 < text.size() && text[end+1] >= '0' && text[end+1] <= '9'))) ++end;
        draw(text.substr(from, end - from), true);
        text.remove_prefix(end);
    }
}
// A verified placement starts with "Verified at #3" and may have additional
// clauses. Older launchers also use this wording in their plain-text notices.
inline std::string_view take_rank(std::string_view& details, std::string_view prefix) {
    constexpr std::string_view separator = " · ";
    if (details.substr(0, prefix.size()) != prefix) return {};
    const auto end = details.find_first_not_of("0123456789", prefix.size());
    const auto rank = details.substr(prefix.size() - 1, end - (prefix.size() - 1));
    if (rank.size() < 2 || rank.size() > 11 ||
        (end != details.npos && details.substr(end, separator.size()) != separator)) return {};
    details = end == details.npos ? std::string_view{} : details.substr(end + separator.size());
    return rank;
}

struct Presentation {
    std::string_view heading, number, details;
};

inline Presentation present(Icon icon, std::string_view text) {
    if (auto rank = take_rank(text, "Estimated at #"); !rank.empty()) return {"EST. RANK", rank, text};
    if (auto rank = take_rank(text, "Verified at #"); !rank.empty()) return {"RANK", rank, text};
    if (icon == Icon::Pending) return {"SCORE", pending_points(text), {}};
    if (icon == Icon::Upload) return {"HI-SCORE", {}, "Uploading score…"};
    if (icon == Icon::Unranked) return {"HI-SCORE", {}, "No leaderboard place for this run."};
    if (icon == Icon::Error && text == "Replay verification failed. This run did not earn a leaderboard place.")
        return {"HI-SCORE", {}, "This score could not be ranked."};
    return {"HI-SCORE", {}, text};
}

// Wrap the same semibold type used by the leaderboard. Keep placement
// clauses on separate lines, and split long words at UTF-8 boundaries.
template<class Measure> inline std::vector<std::string> wrap_lines(std::string_view text, float width, Measure measure) {
    std::vector<std::string> lines;
    text = text.substr(0, text.find('\0'));
    while (!text.empty()) {
        const auto clause_end = text.find('\n');
        const auto dot = text.find("·");
        const auto end = std::min(clause_end, dot);
        auto clause = text.substr(0, end);
        while (!clause.empty()) {
            const auto start = clause.find_first_not_of(" \t\r");
            if (start == clause.npos) break;
            clause.remove_prefix(start);
            size_t fit = 0, last_space = 0;
            float used = 0;
            while (fit < clause.size()) {
                size_t next = fit + 1;
                while (next < clause.size() && (static_cast<unsigned char>(clause[next]) & 0xc0) == 0x80) ++next;
                if (clause[fit] == ' ') last_space = fit;
                used += measure(clause.substr(fit, next - fit));
                if (fit && used > width) break;
                fit = next;
            }
            if (fit < clause.size() && last_space) fit = last_space;
            lines.emplace_back(clause.substr(0, fit));
            clause.remove_prefix(fit);
        }
        if (end == text.npos) break;
        text.remove_prefix(end + (end == dot ? std::string_view("·").size() : 1));
    }
    return lines;
}

inline std::string encode(const Notice& notice) {
    return std::string(1, static_cast<char>(notice.icon)) + "\n" + notice.text;
}

inline Notice decode(std::string_view body) {
    if (body.size() > 2 && body[1] == '\n' && std::string_view("QUPGRIE").find(body[0]) != body.npos)
        return {static_cast<Icon>(body[0]), std::string(body.substr(2))};
    return {Icon::None, std::string(body)}; // Earlier launchers sent plain text.
}

// Twelve-pixel arcade glyphs. Both renderers paint the same horizontal strokes.
inline std::string_view glyph(Icon icon) {
    switch (icon) {
    case Icon::Pending:
    case Icon::Upload: return
        ".....##....."
        "....####...."
        "...######..."
        "..##.##.##.."
        ".##..##..##."
        ".....##....."
        ".....##....."
        ".....##....."
        "............"
        ".##......##."
        ".##########."
        "............";
    case Icon::Place: return
        "..########.."
        "############"
        "##.######.##"
        "##.######.##"
        ".##.####.##."
        "..########.."
        "....####...."
        ".....##....."
        ".....##....."
        "....####...."
        "..########.."
        "............";
    case Icon::Gain: return
        "............"
        "......######"
        "......######"
        ".........###"
        "........####"
        "...##..##.##"
        "..######..##"
        ".###.##....."
        "###........."
        "##.........."
        "............"
        "............";
    case Icon::Retry: return
        "....#####..."
        "..###...##.#"
        ".##......###"
        ".##.....####"
        ".......#####"
        "............"
        "............"
        "#####......."
        "####.....##."
        "###......##."
        "#.##...###.."
        "...#####....";
    case Icon::Unranked: return
        "....####...."
        "..##....##.."
        ".##..##..##."
        ".#...##...#."
        "##........##"
        "##...##...##"
        "##...##...##"
        "##...##...##"
        ".#...##...#."
        ".##......##."
        "..##....##.."
        "....####....";
    case Icon::Error: return
        ".....##....."
        "....####...."
        "....#..#...."
        "...##..##..."
        "...#.##.#..."
        "..##.##.##.."
        "..#..##..#.."
        ".##......##."
        ".#...##...#."
        "##...##...##"
        "############"
        "............";
    default: return {};
    }
}

template<class Fill>
inline void draw(Icon icon, float x, float y, float size, Fill fill) {
    const auto pixels = glyph(icon);
    if (pixels.empty()) return;
    const float unit = size / 12;
    for (int row = 0; row < 12; ++row) {
        int col = 0;
        while (col < 12) {
            const int start = col;
            while (col < 12 && pixels[row * 12 + col] == '#') ++col;
            if (col > start) fill(x + start * unit, y + row * unit, (col - start) * unit, unit);
            else ++col;
        }
    }
}
}
