#pragma once
#include <SDL3/SDL_pixels.h>
#include <SDL3/SDL_rect.h>
#include <cmath>

namespace menu_favicon {
// The 16-pixel master from online/cloudflare-poll/public/favicon.ico.
// Each larger frame in the ICO is an integer enlargement of this sprite.
inline constexpr char pixels[][17] = {
    ".......##.......",
    "......####......",
    "......####......",
    ".....######.....",
    ".....##oo##.....",
    "..#..#oooo#..#..",
    "..#.##oooo##.#..",
    "..####oooo####..",
    ".##############.",
    ".##############.",
    "################",
    "################",
    "###.########.###",
    "##..##.##.##..##",
    "....##....##....",
    "....##....##....",
};
inline constexpr SDL_Color navy{12, 16, 84, 255}, ivory{255, 246, 217, 255}, orange{255, 105, 13, 255};

template<class Fill>
inline void draw(float x, float y, float size, Fill fill) {
    const auto edge = [size](float origin, int i) { return std::round(origin + size * i / 16); };
    const float left = edge(x, 0), top = edge(y, 0);
    fill(SDL_FRect{left, top, edge(x, 16) - left, edge(y, 16) - top}, navy);
    for (int row = 0; row < 16; ++row) {
        const float y0 = edge(y, row), y1 = edge(y, row + 1);
        for (int col = 0; col < 16;) {
            const int start = col;
            const char pixel = pixels[row][col++];
            while (col < 16 && pixels[row][col] == pixel) ++col;
            if (pixel == '.') continue;
            const float x0 = edge(x, start);
            fill(SDL_FRect{x0, y0, edge(x, col) - x0, y1 - y0}, pixel == '#' ? ivory : orange);
        }
    }
}
}
