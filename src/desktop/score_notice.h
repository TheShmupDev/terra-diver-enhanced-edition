#pragma once
#include <string>
#include <string_view>

namespace score_notice {
// Stable tags travel with each message from the launcher to the running game.
enum class Icon : char { None = 0, Upload = 'U', Place = 'P', Gain = 'G', Retry = 'R', Unranked = 'I', Error = 'E' };

struct Notice {
    Icon icon = Icon::None;
    std::string text;
};

inline std::string encode(const Notice& notice) {
    return std::string(1, static_cast<char>(notice.icon)) + "\n" + notice.text;
}

inline Notice decode(std::string_view body) {
    if (body.size() > 2 && body[1] == '\n' && std::string_view("UPGRIE").find(body[0]) != body.npos)
        return {static_cast<Icon>(body[0]), std::string(body.substr(2))};
    return {Icon::None, std::string(body)}; // Earlier launchers sent plain text.
}

// Twelve-pixel arcade glyphs. Both renderers paint the same horizontal strokes.
inline std::string_view glyph(Icon icon) {
    switch (icon) {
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
