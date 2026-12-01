// Original test workstation Quake ReShadeFX preset rendered on a 2560x1440 backbuffer.
// The 352x224 synthetic picture below occupies its central 1920x1440 pixels.
#include "crt_filters.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <utility>
#include <vector>

struct Sample {
    int x, y;
    uint32_t royale;
};
constexpr Sample golden[] = {
    {50, 39, 0x29001d}, {187, 122, 0x1641ff}, {324, 205, 0xffdcdc},
    {461, 288, 0xc6da30}, {598, 371, 0x991f9a}, {735, 454, 0x78b3ef},
    {872, 537, 0xa1ffff}, {1009, 620, 0x11271b}, {1146, 703, 0x3164b0},
    {1283, 786, 0xffffff}, {1420, 869, 0xe06ed9}, {1557, 952, 0x6678a4},
    {1694, 1035, 0x31e2e4}, {1831, 1118, 0x201a88}, {148, 1201, 0xffff48},
    {285, 1284, 0xb513c5}, {422, 1367, 0x836ee3}, {559, 100, 0xe7c406},
    {696, 183, 0xc510d7}, {833, 266, 0xc28460}, {970, 349, 0xd5ffdb},
    {1107, 432, 0x2a189b}, {1244, 515, 0x0f6145}, {1381, 598, 0xaaf514},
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

// A uniform patch isolates the CRT from the game. Its waveform must stay
// fixed in physical screen coordinates through resizes, field and mode changes.
static bool check_screen_grid(crt::Filter& filter, crt::Mode mode) {
    constexpr int dots = 352;
    const int period = mode == crt::Mode::Lottes ? 3 : 2;
    uint32_t tile[4][3]{};
    bool first = true;
    for (int lines : {224, 448}) {
        std::vector<uint32_t> field(dots * lines, 0x808080);
        for (auto [w, h] : {std::pair{1920, 1440}, {2112, 1344}, {713, 535}, {352, lines}, {83, 67}}) {
            const int pitch = w + 3;
            std::vector<uint32_t> out(pitch * h, 0xdeadbeef);
            for (bool integer : {false, true}) {
                int ox = integer ? 5 : 320, oy = integer ? 7 : 0;
                filter.render(mode, field.data(), dots, lines, out.data(), w, h, pitch, integer, ox, oy);
                if (first) {
                    for (int y = h / 2; y < h / 2 + 4; ++y)
                        for (int x = w / 2; x < w / 2 + period; ++x)
                            tile[(y + oy) % 4][(x + ox) % period] = out[y * pitch + x];
                    first = false;
                }
                for (int y = h / 2; y < h / 2 + 12; ++y) {
                    for (int x = w / 2; x < w / 2 + 12; ++x)
                        if (out[y * pitch + x] != tile[(y + oy) % 4][(x + ox) % period])
                            return false;
                    if (out[y * pitch + w] != 0xdeadbeef)
                        return false;
                }
            }
        }
    }
    return tile[0][0] != tile[0][1] && tile[0][0] != tile[1][0];
}

int main() {
    constexpr int sw = 352, sh = 224, w = 1920, h = 1440, pitch = w + 3;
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
        filter.render(mode, source.data(), sw, sh, output.data(), w, h, pitch, false, 320, 0);
        if (mode == crt::Mode::Royale) {
            int sum = 0, worst = 0;
            for (auto p : golden) {
                auto actual = output[p.y * pitch + p.x];
                for (int shift : {0, 8, 16}) {
                    int error = std::abs(int((actual >> shift) & 255) - int((p.royale >> shift) & 255));
                    sum += error;
                    worst = std::max(worst, error);
                }
            }
            double mean = double(sum) / (3 * std::size(golden));
            std::printf("Royale reference error: %.2f mean, %d maximum\n", mean, worst);
            if (mean > 1.6 || worst > 9)
                return 1;
        }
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
        if (!check_screen_grid(filter, mode)) {
            std::fprintf(stderr, "CRT pattern moved or changed pitch during resize\n");
            return 1;
        }

        // Resize to odd dimensions and switch to a double-density Saturn field.
        std::vector<uint32_t> black(sw * sh * 2);
        filter.render(mode, black.data(), sw, sh * 2, output.data(), 83, 67, 83);
        if (std::any_of(output.begin(), output.begin() + 83 * 67, [](uint32_t p) { return p != 0; }))
            return 1;
        filter.render(mode, black.data(), sw, sh, output.data(), 1, 1, 1);
        if (output[0] != 0)
            return 1;
    }
}
