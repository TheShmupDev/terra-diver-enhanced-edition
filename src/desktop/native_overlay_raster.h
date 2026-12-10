#pragma once
#include <SDL3/SDL.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace terra_native_overlay {
// Presentation only: never modifies the guest frame passed to begin().
class Raster {
    const uint32_t* raw{};
    const uint8_t* coverage{};
    int w{}, h{};
    bool painted{};
    std::vector<uint32_t> storage;
    static int cell(float at, int limit) { return int(std::clamp(std::ceil(at - .5f), 0.f, float(limit))); }
public:
    void begin(const uint32_t* pixels, int width, int height) {
        raw = pixels; w = width; h = height; painted = false; coverage = nullptr;
    }
    void protect(const uint8_t* mask) { coverage = mask; }
    bool composited() const { return painted; }
    const uint32_t* data() const { return painted ? storage.data() : raw; }
    void rect(int left, int top, int right, int bottom, SDL_Color c) {
        left = std::clamp(left, 0, w); right = std::clamp(right, 0, w);
        top = std::clamp(top, 0, h); bottom = std::clamp(bottom, 0, h);
        if (!c.a || left >= right || top >= bottom) return;
        if (!painted) {
            storage.assign(raw, raw + size_t(w) * h);
            painted = true;
        }
        const auto packed = 0xff000000u | (uint32_t(c.r) << 16) | (uint32_t(c.g) << 8) | c.b;
        for (int y = top; y < bottom; ++y) {
            auto* row = storage.data() + size_t(y) * w;
            const auto* mask = coverage ? coverage + size_t(y) * w : nullptr;
            if (c.a == 255 && !mask) {
                std::fill(row + left, row + right, packed);
            } else {
                const unsigned a = c.a;
                auto blend = [a](unsigned over, unsigned under) { return (over*a + under*(255-a) + 127)/255; };
                for (int x = left; x < right; ++x) {
                    if (mask && mask[x]) continue;
                    if (a == 255) { row[x] = packed; continue; }
                    const uint32_t old = row[x];
                    row[x] = 0xff000000u | (blend(c.r, (old >> 16)&255u) << 16) |
                             (blend(c.g, (old >> 8)&255u) << 8) | blend(c.b, old&255u);
                }
            }
        }
    }
    void point(SDL_FPoint p, SDL_Color color) {
        // Exactly one native colored pixel with a one-pixel border.
        if (!std::isfinite(p.x) || !std::isfinite(p.y) ||
            p.x < 0 || p.y < 0 || p.x >= w || p.y >= h) return;
        const int x = int(std::floor(p.x)), y = int(std::floor(p.y));
        rect(x - 1, y - 1, x + 2, y + 2, {16, 12, 25, 255});
        rect(x, y, x + 1, y + 1, {color.r, color.g, color.b, 255});
    }
    static SDL_Color color(SDL_FColor c) {
        auto byte = [](float x) { return Uint8(std::clamp(x, 0.f, 1.f)*255.f + .5f); };
        return {byte(c.r), byte(c.g), byte(c.b), byte(c.a)};
    }
    void line(SDL_FPoint a, SDL_FPoint b, SDL_Color c) {
        if (!std::isfinite(a.x) || !std::isfinite(a.y) || !std::isfinite(b.x) || !std::isfinite(b.y)) return;
        const SDL_FRect bounds{0, 0, float(w), float(h)};
        if (!SDL_GetRectAndLineIntersectionFloat(&bounds, &a.x, &a.y, &b.x, &b.y)) return;
        int x = std::clamp(int(a.x), 0, w-1), y = std::clamp(int(a.y), 0, h-1);
        const int tx = std::clamp(int(b.x), 0, w-1), ty = std::clamp(int(b.y), 0, h-1);
        const int dx = std::abs(tx-x), dy = -std::abs(ty-y), sx = x < tx ? 1 : -1, sy = y < ty ? 1 : -1;
        int error = dx+dy;
        for (;;) {
            rect(x, y, x+1, y+1, c);
            if (x == tx && y == ty) break;
            const int twice = error*2;
            if (twice >= dy) { error += dy; x += sx; }
            if (twice <= dx) { error += dx; y += sy; }
        }
    }
    void triangle(SDL_FPoint a, SDL_FPoint b, SDL_FPoint c, SDL_FColor color_value) {
        if (!std::isfinite(a.x) || !std::isfinite(a.y) || !std::isfinite(b.x) || !std::isfinite(b.y) ||
            !std::isfinite(c.x) || !std::isfinite(c.y)) return;
        if (a.y > b.y) std::swap(a,b);
        if (b.y > c.y) std::swap(b,c);
        if (a.y > b.y) std::swap(a,b);
        if (a.y == c.y) return;
        const int start = cell(a.y,h), stop = cell(c.y,h);
        const auto tint = color(color_value);
        const auto slope = [](SDL_FPoint lo, SDL_FPoint hi) { return (hi.x-lo.x)/(hi.y-lo.y); };
        const float long_slope = slope(a,c), first = a.y != b.y ? slope(a,b) : 0.f,
                    last = b.y != c.y ? slope(b,c) : 0.f;
        // Half-open edge rules give adjacent triangles exactly one owner at
        // the shared edge, so alpha does not darken across a split quad.
        for (int y = start; y < stop; ++y) {
            const float at = y + .5f;
            const float x0 = a.x + (at-a.y)*long_slope;
            const float x1 = at < b.y ? a.x + (at-a.y)*first : b.x + (at-b.y)*last;
            if (std::isfinite(x0) && std::isfinite(x1))
                rect(cell(std::min(x0,x1),w), y, cell(std::max(x0,x1),w), y+1, tint);
        }
    }
};
} // namespace terra_native_overlay
