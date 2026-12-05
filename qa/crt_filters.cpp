// Original ReShade shaders at four output rows per source line. The
// 352x224 input occupies the central 1920x896 of a 2560x896 backbuffer.
#include "crt_filters.h"
#include "crt_budget.h"
#include "picture_scale.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <utility>
#include <vector>

struct Sample {
    int x, y;
    uint32_t royale, lottes;
};
constexpr Sample golden[] = {
    {50, 39, 0x310002, 0x450002}, {187, 122, 0x32421b, 0x76572b}, {324, 205, 0x6aff52, 0x33d348},
    {461, 288, 0x0c1566, 0x194566}, {598, 371, 0x0674e9, 0x186ebf}, {735, 454, 0xdc0bff, 0xc70dff},
    {872, 537, 0xffc4de, 0xe8a7a4}, {1009, 620, 0xd0b69d, 0xff9785}, {1146, 703, 0xc20d70, 0x9e1cbd},
    {1283, 786, 0xe3b3ff, 0xb1f7e2}, {1420, 59, 0x220216, 0x5b0528}, {1557, 142, 0x228c23, 0x32845b},
    {1694, 225, 0x47ff87, 0x21ff44}, {1831, 308, 0x062213, 0x1a4045}, {148, 391, 0xd70b36, 0xff104b},
    {285, 474, 0xfd5937, 0xc76e7e}, {422, 557, 0xebffff, 0xb7ffd7}, {559, 640, 0x9a21d0, 0xda35ae},
    {696, 723, 0x8198dd, 0x7681e8}, {833, 806, 0x8400a5, 0x7f0090}, {970, 79, 0x067b12, 0x1a7121},
    {1107, 162, 0x92ff52, 0xc7e5ad}, {1244, 245, 0xff8786, 0xe97345}, {1381, 328, 0xd2b937, 0xff9a4f},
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

// Count distinct bright scanline bands in a uniform patch, excluding the bezel.
static bool check_screen_grid(crt::Filter& filter, crt::Mode mode) {
    constexpr int dots = 352;
    int mask_period = mode == crt::Mode::Royale ? 2 : 3;
    for (int lines : {224, 448}) {
        std::vector<uint32_t> field(dots * lines, 0x808080);
        for (auto [w, h] : {std::pair{1920, 1440}, {2112, 1344}, {713, 535}, {704, 2 * lines}, {352, lines}, {83, 67}}) {
            int pitch = w + 3;
            std::vector<uint32_t> out(pitch * h, 0xdeadbeef);
            for (bool integer : {false, true}) {
                int ox = integer ? 5 : 320, oy = integer ? 7 : 0;
                filter.render(mode, field.data(), dots, lines, out.data(), w, h, pitch, integer, ox, oy);
                // Sample the same screen mask phase, including odd letterbox origins.
                int x = w / 2;
                x += (mask_period - (x + ox) % mask_period) % mask_period;
                int peaks = 0, darkest = 255, brightest = 0;
                int first = int(std::lround(12.0 * h / lines));
                int last = int(std::lround(double(lines - 12) * h / lines));
                for (int y = first; y <= last; ++y) {
                    const auto* row = out.data() + size_t(y) * pitch;
                    if (row[x] != row[x + mask_period] || row[w] != 0xdeadbeef)
                        return false;
                    int value = row[x] & 255;
                    darkest = std::min(darkest, value);
                    brightest = std::max(brightest, value);
                }
                int threshold = (darkest + brightest) / 2;
                for (int y = first; y < last; ++y) {
                    if (int(out[y * pitch + x] & 255) > threshold &&
                        int(out[(y - 1) * pitch + x] & 255) <= threshold)
                        ++peaks;
                }
                if ((h >= 3 * lines || h == 2 * lines) && peaks != lines - 24) {
                    std::fprintf(stderr, "Counted %d interior beams for %d source rows at %dx%d\n",
                                 peaks, lines - 24, w, h);
                    return false;
                }
                if (out[(h / 2) * pitch + x] == out[(h / 2) * pitch + x + 1])
                    return false;
            }
        }
    }
    return true;
}

static bool check_playback_budget() {
    using terra_crt::Quality;
    static_assert(terra_crt::account_present(true, false));
    static_assert(!terra_crt::account_present(true, true));
    static_assert(!terra_crt::account_present(false, false));
    static_assert(!terra_crt::account_present(false, true));
    terra_crt::FrameBudget budget;
    constexpr uint64_t period = 16683000, slow = 50000000, fast = 7500000;
    constexpr Quality full{2, 1}, reduced{2, 2}, lighter{2, 3}, lottes{1, 3}, off{0, 1};
    if (terra_crt::reduced_size(2880, 2160, 352, 224, 2) != std::pair{1440, 1080} ||
        terra_crt::reduced_size(1920, 1440, 352, 448, 2) != std::pair{1792, 1344} ||
        terra_crt::reduced_size(640, 480, 352, 224, 2) != std::pair{640, 480})
        return false;
    if (budget.level(2, 2880, 2160, 352, 224) != full || budget.record(slow, period) != full ||
        budget.record(slow, period) != full || budget.record(fast, period) != full)
        return false;
    for (int i = 0; i < 4; ++i)
        if (budget.record(fast, period) != full) return false;
    if (budget.record(slow, period) != full || budget.record(slow, period) != reduced ||
        budget.level(2, 2880, 2160, 352, 224) != reduced)
        return false;
    for (int i = 0; i < 120; ++i)
        if (budget.record(fast, period) != reduced) return false;
    if (budget.record(slow, period) != reduced || budget.record(slow, period) != lighter ||
        budget.record(slow, period) != lighter || budget.record(slow, period) != lighter ||
        budget.record(slow, period) != lottes ||
        budget.record(slow, period) != lottes || budget.record(slow, period) != lottes ||
        budget.record(slow, period) != off || budget.level(2, 2880, 2160, 352, 224) != off ||
        budget.level(2, 1600, 1200, 352, 224) != full ||
        budget.level(1, 1600, 1200, 352, 224) != Quality{1, 1})
        return false;
    budget.reset();
    return budget.level(2, 2880, 2160, 352, 224) == full;
}

int main() {
    using namespace terra_picture;
    if (!check_playback_budget()) {
        std::fprintf(stderr, "CRT frame budget fallback changed\n");
        return 1;
    }
    // These are physical picture dimensions, excluding PAL blanking.
    if (size(2560, 1440, 352, 224, false, Fit) != std::pair{1920, 1440} ||
        size(2560, 1440, 352, 224, false, Integer4x3) != std::pair{1792, 1344} ||
        size(2560, 1440, 352, 224, false, SquarePixels) != std::pair{2112, 1344} ||
        size(2560, 1440, 352, 448, false, Integer4x3) != std::pair{1792, 1344} ||
        size(2560, 1440, 704, 224, false, Integer4x3) != std::pair{1792, 1344} ||
        size(1000, 1440, 352, 224, false, Integer4x3) != std::pair{896, 672} ||
        size(2560, 1440, 352, 224, true, Integer4x3) != std::pair{1707, 1120} ||
        size(201, 100, 352, 224, false, Integer4x3) != std::pair{133, 100} ||
        from_setting("integer") != SquarePixels || from_setting("integer-4x3") != Integer4x3 ||
        from_setting("tv") != Fit || from_setting("") != Fit) {
        std::fprintf(stderr, "Picture scale dimensions or saved selection changed\n");
        return 1;
    }

    constexpr int sw = 352, sh = 224, w = 1920, h = 896, pitch = w + 3;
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
        std::printf("%s reference error: %.2f mean, %d maximum\n",
                    mode == crt::Mode::Lottes ? "Lottes" : "Royale", mean, worst);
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
