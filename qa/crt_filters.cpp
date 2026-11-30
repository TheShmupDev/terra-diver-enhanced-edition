// Independent samples rendered by the original Lottes Fast GLSL and test workstation
// Quake ReShadeFX shaders on a 1056 x 896 raster (352 Royale triads).
// Lottes blends its grille with its neutral mean at 960/352 display pixels per dot.
// Pillow downsamples each reference in linear light to 960 x 720.
#include "crt_filters.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <vector>

struct Sample {
    int x, y;
    uint32_t lottes, royale;
};
constexpr Sample golden[] = {
    {37, 19, 0x5b0042, 0x440018},   {144, 86, 0xa18bb8, 0xb776eb},  {251, 153, 0x09e144, 0x18da51},
    {358, 220, 0x5c85e0, 0x85d6f8}, {465, 287, 0xbe29b5, 0xd52adc}, {572, 354, 0x2f849c, 0x4781b2},
    {679, 421, 0x43345c, 0x4c2f59}, {786, 488, 0x929f8e, 0x92ae83}, {893, 555, 0xea1b73, 0xfa1487},
    {40, 622, 0x96c032, 0xa3cc3b},  {147, 689, 0xbd4f62, 0xfc8aa3}, {254, 36, 0x727181, 0xdacbdb},
    {361, 103, 0xc23122, 0xdb4029}, {468, 170, 0x39a65b, 0x2cdf83}, {575, 237, 0x7b304d, 0x8e268c},
    {682, 304, 0xc7b536, 0xfbd84c}, {789, 371, 0x4570a7, 0x55a5d5}, {896, 438, 0x8dbea2, 0x9ee9c2},
    {43, 505, 0x324aa5, 0x4255d4},  {150, 572, 0x830ca5, 0x880892}, {257, 639, 0xc14e53, 0xe83ec5},
    {364, 706, 0x24ad9b, 0x26fad8}, {471, 53, 0xd78e91, 0xf48da9}, {578, 120, 0x2fe9b0, 0x62fdd9},
};

static bool check_scanlines(crt::Filter& filter, crt::Mode mode, int lines, int w, int h) {
    constexpr int dots = 352;
    std::vector<uint32_t> source(dots * lines), output(w * h);
    for (int line = 3; line < lines; line += 7)
        std::fill_n(source.data() + line * dots, dots, 0xffffff);
    filter.render(mode, source.data(), dots, lines, output.data(), w, h, w);
    // Each isolated source row must land at its own screen position, even
    // when title and gameplay use the same non-integer output rectangle.
    for (int line = 10; line < lines - 7; line += 7) {
        int y = int((line + 0.5) * h / lines);
        int gap = int((line + 3.5) * h / lines);
        int peak = 0;
        for (int dy = -1; dy <= 1; ++dy)
            peak = std::max(peak, int(output[(y + dy) * w + w / 2] & 255));
        if (peak < 64 + int(output[gap * w + w / 2] & 255)) {
            std::fprintf(stderr, "Lost source line %d of %d at %dx%d\n", line, lines, w, h);
            return false;
        }
    }
    return true;
}

static bool check_integer_lottes(crt::Filter& filter, int sx, int sy, int lines) {
    constexpr int dots = 352;
    const int w = sx * dots, h = sy * lines, pitch = w + 3;
    std::vector<uint32_t> field(dots * lines, 0x808080), out(pitch * h, 0xdeadbeef);
    auto render = [&] { filter.render(crt::Mode::Lottes, field.data(), dots, lines, out.data(), w, h, pitch, true); };
    render();
    int high = 0, low = 255;
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            auto c = out[y * pitch + x];
            // Every source dot has the same beam phase, even in the corners.
            if (c != out[(y % sy) * pitch + x % sx] || (sx < 3 && c != (c & 255) * 0x010101u))
                return false;
        }
        int luma = int(out[y * pitch] & 255);
        high = std::max(high, luma);
        low = std::min(low, luma);
        if (out[y * pitch + w] != 0xdeadbeef)
            return false;
    }
    if (sy > 1 && high - low < 15)
        return false;
    if (sy == 1) {
        // At field height a one-line stroke must survive without lighting its neighbours.
        std::fill(field.begin(), field.end(), 0);
        std::fill_n(field.begin() + (lines / 2) * dots, dots, 0xffffff);
        render();
        if (out[(h / 2) * pitch + w / 2] == 0 || out[(h / 2 - 1) * pitch + w / 2] != 0 ||
            out[(h / 2 + 1) * pitch + w / 2] != 0)
            return false;
    }
    return true;
}

int main() {
    constexpr int sw = 352, sh = 224, w = 960, h = 720, pitch = w + 3;
    constexpr uint32_t guard = 0xdec0de;
    std::vector<uint32_t> source(sw * sh);
    for (int y = 0; y < sh; ++y)
        for (int x = 0; x < sw; ++x) {
            unsigned r = (x * 7 + y * 3) % 256;
            unsigned g = (x / 24 * 52 + y / 16 * 38) % 256;
            unsigned b = ((x ^ y) * 5) % 256;
            source[y * sw + x] = (r << 16) | (g << 8) | b;
        }
    crt::Filter filter;
    std::vector<uint32_t> output(pitch * h);
    for (auto mode : {crt::Mode::Lottes, crt::Mode::Royale}) {
        std::fill(output.begin(), output.end(), guard);
        filter.render(mode, source.data(), sw, sh, output.data(), w, h, pitch);
        int sum = 0, worst = 0;
        for (auto p : golden) {
            auto actual = output[p.y * pitch + p.x];
            auto expected = mode == crt::Mode::Lottes ? p.lottes : p.royale;
            for (int shift : {0, 8, 16}) {
                int error = std::abs(int((actual >> shift) & 255) - int((expected >> shift) & 255));
                sum += error;
                worst = std::max(worst, error);
            }
        }
        double mean = double(sum) / (3 * std::size(golden));
        std::printf("%s reference channel error: %.2f mean, %d maximum\n",
                    mode == crt::Mode::Lottes ? "Lottes Fast" : "CRT Royale", mean, worst);
        if (mean > 1.6 || worst > 9)
            return 1;
        for (int y = 0; y < h; ++y)
            for (int x = w; x < pitch; ++x)
                if (output[y * pitch + x] != guard)
                    return 1;

        for (int lines : {224, 448}) {
            if (!check_scanlines(filter, mode, lines, 352, lines) ||
                !check_scanlines(filter, mode, lines, 713, 535) ||
                !check_scanlines(filter, mode, lines, 1408, 1056))
                return 1;
        }
        // At 1:1 a display pixel covers a full beam and a full mask period.
        std::vector<uint32_t> gray(sw * sh, 0x808080);
        filter.render(mode, gray.data(), sw, sh, output.data(), sw, sh, sw);
        int darkest = 255, lightest = 0;
        for (int y = sh / 2 - 8; y < sh / 2 + 8; ++y)
            for (int x = sw / 2 - 8; x < sw / 2 + 8; ++x)
                for (int shift : {0, 8, 16}) {
                    int v = (output[y * sw + x] >> shift) & 255;
                    darkest = std::min(darkest, v);
                    lightest = std::max(lightest, v);
                }
        if (lightest - darkest > 2 || darkest < 64)
            return 1;

        // Resize to odd dimensions and switch to a double-density Saturn field.
        std::vector<uint32_t> black(sw * sh * 2);
        filter.render(mode, black.data(), sw, sh * 2, output.data(), 83, 67, 83);
        if (std::any_of(output.begin(), output.begin() + 83 * 67, [](uint32_t p) { return p != 0; }))
            return 1;
        filter.render(mode, black.data(), sw, sh, output.data(), 1, 1, 1);
        if (output[0] != 0)
            return 1;
    }
    for (int scale : {1, 2, 3, 4}) {
        if (!check_integer_lottes(filter, scale, scale, 224) ||
            !check_integer_lottes(filter, 2 * scale, scale, 448)) {
            std::fprintf(stderr, "Lottes integer grid failed at %dx\n", scale);
            return 1;
        }
    }
}
