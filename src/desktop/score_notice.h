#pragma once
#include <algorithm>
#include <cstdint>
#include <utility>
#include <vector>
#include <string>
#include <string_view>

namespace score_notice {
// Stable tags travel with each message from the launcher to the running game.
enum class Icon : char { None = 0, Pending = 'Q', Upload = 'U', Place = 'P', Gain = 'G', Retry = 'R', Unranked = 'I', Error = 'E' };

inline constexpr int display_seconds(Icon icon) {
    return icon == Icon::Upload || icon == Icon::Place || icon == Icon::Gain ? 6 : 12;
}

struct Notice {
    Icon icon = Icon::None;
    std::string text;
};

// The first line carries this credit's total, even if it doesn't place.
inline std::string points_line(uint32_t points) {
    std::string score = std::to_string(points);
    for (int i = int(score.size()) - 3; i > 0; i -= 3) score.insert(size_t(i), ",");
    return score + " points\n";
}

inline Notice result(uint32_t points, unsigned place = 0, unsigned previous = 0) {
    auto text = points_line(points);
    if (!place) return {Icon::Place, text + "Rank unavailable"};
    text += "#" + std::to_string(place);
    if (previous > place) text += " · +" + std::to_string(previous - place);
    // A new personal best can leave the pilot in the same position.
    return {previous ? Icon::Gain : Icon::Place, std::move(text)};
}

inline Notice not_personal_best(uint32_t points, unsigned previous) {
    return {Icon::Place, points_line(points) + "STILL #" + std::to_string(previous)};
}

inline constexpr std::string_view scoring_label(int mask, bool arcade) {
    if (mask == 0) return "Original scoring";
    if (mask == 7) return "Fixed scoring";
    if (arcade && mask > 0 && mask < 7) return "Partial fixes";
    return {};
}

inline Notice with_run_details(Notice notice, bool enhanced, bool arcade, unsigned difficulty, int mask = -1) {
    notice.text += enhanced ? "\nEnhanced Edition" : arcade ? "\nST-V Arcade" : "\nSega Saturn";
    if (difficulty >= 1 && difficulty <= 8) notice.text += " · Difficulty " + std::to_string(difficulty);
    if (const auto mode = scoring_label(mask, arcade); !mode.empty()) {
        notice.text += " · ";
        notice.text += mode;
    }
    return notice;
}

// The in-game host uses an English-only font. Translate only the launcher's
// own copy, not the notice passed between processes.
inline void localize_scoring_label(Notice& notice) {
    if (notice.icon != Icon::Place && notice.icon != Icon::Gain) return;
    constexpr std::string_view separator = " · ";
    const auto at = notice.text.rfind(separator);
    if (at == std::string::npos) return;
    const auto start = at + separator.size();
    const auto label = std::string_view(notice.text).substr(start);
    if (label == "Original scoring") notice.text.replace(start, label.size(), "オリジナル");
    else if (label == "Fixed scoring") notice.text.replace(start, label.size(), "修正版");
    else if (label == "Partial fixes") notice.text.replace(start, label.size(), "一部修正");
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
struct Presentation {
    std::string_view heading, number, details;
    std::string_view rank{}, subtitle{};
};

inline Presentation present(Icon icon, std::string_view text) {
    constexpr std::string_view split = " points\n", separator = " · ";
    const auto end = text.find(split);
    if ((icon == Icon::Place || icon == Icon::Gain) && end != text.npos) {
        const auto score = text.substr(0, end);
        const auto body = text.substr(end + split.size());
        const auto newline = body.find('\n');
        const auto placement = body.substr(0, newline);
        const auto subtitle = newline == body.npos ? std::string_view{} : body.substr(newline + 1);
        if (placement.substr(0, 7) == "STILL #")
            return {"LEADERBOARD", score, {}, placement, subtitle};
        if (placement.empty() || placement.front() != '#')
            return {"YOUR SCORE", score, {}, "RANK N/A", subtitle};

        // Older launchers append status prose. Only show a numeric gain.
        const auto divider = placement.find(separator);
        const auto rank = placement.substr(0, divider);
        const auto gain = divider == placement.npos ? std::string_view{} : placement.substr(divider + separator.size());
        const bool numeric = gain.size() > 1 && gain.front() == '+' && gain.find_first_not_of("0123456789", 1) == gain.npos;
        return {icon == Icon::Gain ? "NEW BEST!" : "LEADERBOARD", score,
                numeric ? gain : std::string_view{}, rank, subtitle};
    }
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
    case Icon::Gain:
    case Icon::Place: return
        "...######..."
        ".##########."
        ".#.######.#."
        ".#..####..#."
        "..########.."
        "....####...."
        ".....##....."
        ".....##....."
        ".....##....."
        "....####...."
        "...######..."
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
