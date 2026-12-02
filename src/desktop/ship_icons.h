#pragma once
#include <SDL3/SDL_rect.h>
#include <string_view>

namespace ship_icon {
struct Craft { unsigned colour; std::string_view pixels; };
inline constexpr int width = 14, height = 13;
inline constexpr Craft fleet[] = {
    {0xdb623e, // toryu
     "......22......"
     ".....2112....."
     ".....2112....."
     ".....2332....."
     "....213312...."
     "..2.211112.2.."
     ".212211112212."
     "21122111122112"
     "21112211221112"
     ".222211112222."
     "....211112...."
     "....212212...."
     ".....2..2....."},
    {0x498cd9, // shiden
     "......22......"
     ".....2332....."
     "...2.2332.2..."
     "..2122112212.."
     "..2122112212.."
     ".211221122112."
     ".211211112112."
     "21112111121112"
     "21112111121112"
     "2112.2112.2112"
     ".22..2112..22."
     ".....2..2....."
     ".............."},
    {0x71a773, // hoga
     "...22....22..."
     "..2332..2332.."
     "..2132..2312.."
     ".21112..21112."
     ".211122221112."
     ".211111111112."
     "21111233211112"
     "21112233221112"
     "21112.22.21112"
     "21112....21112"
     ".2112....2112."
     ".2222....2222."
     "..22......22.."},
    {0xdfa938, // oubu
     "......22......"
     "......11......"
     ".....2112....."
     "....213312...."
     "...21133112..."
     "..2111111112.."
     ".211211112112."
     "21122111122112"
     "212.211112.212"
     "22.21122112.22"
     "..2112..2112.."
     "..222....222.."
     ".............."},
};

template<class Fill>
inline void draw(int ship, float x, float y, float scale, Fill fill) {
    if (ship < 1 || ship > 4) return;
    const auto& craft = fleet[ship-1];
    for (int row = 0; row < height; ++row) {
        for (int col = 0; col < width; ++col) {
            char pixel = craft.pixels[row*width + col];
            if (pixel == '.') continue;
            unsigned ink = pixel == '1' ? craft.colour : pixel == '2' ? 0x293746 : 0xeff2d5;
            fill(SDL_FRect{x+col*scale, y+row*scale, scale, scale}, ink);
        }
    }
}
}
