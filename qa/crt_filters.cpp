// Royale ReShade reference and independently evaluated native-grid Lottes.
// The 352x224 input occupies the central 1920x896 of a 2560x896 backbuffer.
#include "crt_filters.h"
#include "crt_modes.h"
#include "picture_scale.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <utility>
#include <vector>

struct Sample {
    int x, y;
    uint32_t royale;
};
constexpr Sample golden[] = {
    {50, 39, 0x310002}, {187, 122, 0x32421b}, {324, 205, 0x6aff52},
    {461, 288, 0x0c1566}, {598, 371, 0x0674e9}, {735, 454, 0xdc0bff},
    {872, 537, 0xffc4de}, {1009, 620, 0xd0b69d}, {1146, 703, 0xc20d70},
    {1283, 786, 0xe3b3ff}, {1420, 59, 0x220216}, {1557, 142, 0x228c23},
    {1694, 225, 0x47ff87}, {1831, 308, 0x062213}, {148, 391, 0xd70b36},
    {285, 474, 0xfd5937}, {422, 557, 0xebffff}, {559, 640, 0x9a21d0},
    {696, 723, 0x8198dd}, {833, 806, 0x8400a5}, {970, 79, 0x067b12},
    {1107, 162, 0x92ff52}, {1244, 245, 0xff8786}, {1381, 328, 0xd2b937},
};

// Independent scalar reference at >=3x vertical scale, without any cached
// tap tables. CRT beam samples game pixels, while its grille samples raster x.
static uint32_t native_lottes(const std::vector<uint32_t>& source, int sw, int sh,
                              int w, int h, int x, int y, int ox) {
    const double u = (x + .5) * sw / w, v = (y + .5) * sh / h;
    const int cx = int(u), cy = int(v);
    const double dx = .5 - std::round((u - cx) * 128) / 128;
    const double dy = .5 - std::round((v - cy) * 128) / 128;
    uint32_t out = 0;
    for (int channel = 0; channel < 3; ++channel) {
        const int shift = 16 - channel * 8;
        double sum = 0;
        for (int sy = -1; sy <= 1; ++sy) {
            const int rx = sy == 0 ? 2 : 1;
            double row = 0, mass = 0;
            for (int sx = -rx; sx <= rx; ++sx) {
                const double hw = std::exp2(-3 * (dx + sx) * (dx + sx));
                mass += hw;
                if (cx + sx < 0 || cx + sx >= sw || cy + sy < 0 || cy + sy >= sh) continue;
                const auto pixel = source[(cy + sy) * sw + cx + sx];
                const double c = ((pixel >> shift) & 255) / 255.0;
                row += hw * (c <= .04045 ? c / 12.92 : std::pow((c + .055) / 1.055, 2.4));
            }
            sum += (row / mass) * std::exp2(-8 * (dy + sy) * (dy + sy));
        }
        const double mask = (x + ox) % 3 == channel ? 3 : 1;
        const double c = std::round(std::clamp(sum * mask, 0., 1.) * 4096) / 4096;
        const double srgb = c <= .0031308 ? c * 12.92 : 1.055 * std::pow(c, 1. / 2.4) - .055;
        out |= uint32_t(std::lround(255 * srgb)) << shift;
    }
    return out;
}

static bool check_native_grid(crt::Filter& filter) {
    constexpr terra_picture::Mode modes[]{terra_picture::Fit, terra_picture::Integer4x3, terra_picture::SquarePixelsFit};
    for (int sw : {352, 704}) for (int sh : {224, 448}) for (auto mode : modes) {
        const auto [w, h] = terra_picture::size(2560, 1440, sw, sh, false, mode);
        const int ox = (2560 - w) / 2;
        std::vector<uint32_t> source(sw * sh), output(w * h);
        for (int cy = 0; cy < sh; ++cy) for (int cx = 0; cx < sw; ++cx)
            source[cy * sw + cx] = (cx % 2 ? 0x00ff00 : 0) | (cy % 2 ? 0xff0000 : 0);
        // Standalone blue impulse, distinct from line and column patterns.
        source[(sh / 2) * sw + sw / 2] |= 0x0000ff;
        filter.render(crt::Mode::Lottes, source.data(), sw, sh, output.data(), w, h, w,
                      mode == terra_picture::Integer4x3, ox, 0);
        const int mid_x = int((sw / 2 + .5) * w / sw), mid_y = int((sh / 2 + .5) * h / sh);
        if ((output[mid_y * w + mid_x] & 255) < 80) return false;
        for (int y : {0, 1, mid_y - 4, mid_y, mid_y + 4, h - 1}) {
            for (int x = 0; x < w; x += 1) {
                const auto actual = output[y * w + x];
                const auto want = native_lottes(source, sw, sh, w, h, x, y, ox);
                for (int shift : {0, 8, 16})
                    if (std::abs(int((actual >> shift) & 255) - int((want >> shift) & 255)) > 1) {
                        std::fprintf(stderr, "Native grid mismatch %dx%d -> %dx%d at %d,%d\n", sw, sh, w, h, x, y);
                        return false;
                    }
            }
        }
        std::printf("Lottes native grid %dx%d -> %dx%d (%s): passed\n", sw, sh, w, h,
                    terra_picture::names[mode]);
    }
    return true;
}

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

// Scalar flat CRTS_2_TAP reference, independent of cached native tables.
static uint32_t native_lottes_lite(const std::vector<uint32_t>& source, int sw, int sh,
                                  int w, int h, int x, int y, int origin) {
    const double u = (x + .5) * sw / w - .5, v = (y + .5) * sh / h - .5;
    const int sx = int(std::floor(u)), sy = int(std::floor(v));
    const double t = u - sx, f = v - sy;
    const double blend = 6 * std::pow(t, 5) - 15 * std::pow(t, 4) + 10 * std::pow(t, 3);
    const auto beam = [](double d) { return (1 + std::cos(std::min(.5, d * .75) * 6.283185307179586)) / 2; };
    double channels[3]{};
    for (int c = 0; c < 3; ++c) {
        const auto lin = [&](int px, int py) {
            const auto rgb = source[std::clamp(py, 0, sh - 1) * sw + std::clamp(px, 0, sw - 1)];
            const double v = ((rgb >> (16 - c * 8)) & 255) / 255.;
            return v <= .04045 ? v / 12.92 : std::pow((v + .055) / 1.055, 2.4);
        };
        const auto row = [&](int py) { return lin(sx, py) * (1 - blend) + lin(sx + 1, py) * blend; };
        channels[c] = (row(sy) * beam(f) + row(sy + 1) * beam(1 - f)) * ((x + origin) % 3 == c ? .5 : 1.);
    }
    const double mid = .18 / (.75 * .875);
    const double a = (mid - .18) / (.82 * mid);
    const double exposure = 1 / (std::max({channels[0], channels[1], channels[2]}) * a + (1 - a));
    uint32_t output = 0;
    for (double rgb : channels) {
        const double q = std::round(std::clamp(rgb * exposure, 0., 1.) * 4096) / 4096;
        const double srgb = q <= .0031308 ? q * 12.92 : 1.055 * std::pow(q, 1. / 2.4) - .055;
        output = (output << 8) | uint32_t(std::lround(255 * srgb));
    }
    return output;
}

static bool check_lottes_lite(crt::Filter& filter, const std::vector<uint32_t>& source, int sw, int sh) {
    using namespace terra_crt;
    static_assert(from_setting("lottes-fast") == Lottes && from_setting("royale") == Royale &&
                  from_setting("lottes-lite") == LottesLite && from_setting("pvm") == Pvm && from_setting("") == Off);
    for (auto [w, h] : {std::pair{1920, 1440}, {705, 529}, {83, 67}, {1, 1}}) {
        constexpr uint32_t guard = 0xdec0de;
        const int pitch = w + 4;
        std::vector<uint32_t> output(pitch * h, guard);
        for (int origin : {0, 5}) {
            filter.render(crt::Mode::LottesLite, source.data(), sw, sh, output.data(), w, h, pitch, false, origin, 9);
            for (int y = 0; y < h; y += 7) {
                for (int x = 0; x < w; x += 3) {
                    const auto expected = native_lottes_lite(source, sw, sh, w, h, x, y, origin);
                    const auto actual = output[y * pitch + x];
                    for (int shift : {16, 8, 0})
                        if (std::abs(int((expected >> shift) & 255) - int((actual >> shift) & 255)) > 1)
                            return false;
                }
            }
            for (int y = 0; y < h; ++y)
                for (int x = w; x < pitch; ++x)
                    if (output[y * pitch + x] != guard) return false;
        }
    }
    return true;
}

// Samples from the original EasyMode CRT Aperture shader on the synthetic
// frame below. Reference settings: RGB mask at .10, halation .055, diffusion
// .025, remaining parameters at their defaults, 1440p 4:3 Integer.
static bool check_pvm(crt::Filter& filter, const std::vector<uint32_t>& source) {
    constexpr int w = 1792, h = 1344, pitch = w + 3;
    constexpr uint32_t guard = 0xdeadbeef;
    constexpr struct { int x, y; uint32_t rgb; } samples[] = {
        {0, 2, 0x000000}, {60, 41, 0x400017}, {61, 41, 0x3c0014}, {62, 41, 0x3d0013},
        {120, 95, 0xb4094e}, {121, 95, 0xa10b4d}, {122, 95, 0xa40e54}, {452, 425, 0x17117b},
        {977, 937, 0x04afa4}, {913, 886, 0x9bd19d}, {1016, 543, 0x907039}, {1575, 1232, 0xe739cc},
        {1791, 1343, 0x139957}, {1781, 973, 0x4b2dda}, {255, 338, 0x35cd32}, {255, 339, 0x36db41},
        {255, 340, 0x33cd32}, {255, 341, 0x2baa0f}, {255, 342, 0x1f790d}, {733, 479, 0xaba761},
        {734, 479, 0xad9f51}, {735, 479, 0xc2a33c}, {1690, 257, 0x66d5bf}, {1270, 1177, 0x07b50e}
    };
    std::vector<uint32_t> output(pitch * h, guard);
    filter.render(crt::Mode::Pvm, source.data(), 352, 224, output.data(), w, h, pitch, true, 384, 48);
    for (auto [x, y, expected] : samples) {
        auto actual = output[y * pitch + x];
        for (int shift : {0, 8, 16}) {
            if (std::abs(int((actual >> shift) & 255) - int((expected >> shift) & 255)) > 2) {
                std::fprintf(stderr, "PVM mismatch at %d,%d: %06x vs %06x\n", x, y, actual, expected);
                return false;
            }
        }
    }
    for (int y = 0; y < h; ++y)
        for (int x = w; x < pitch; ++x)
            if (output[y * pitch + x] != guard) return false;
    std::puts("PVM aperture reference and pitch passed");
    return true;
}

int main() {
    using namespace terra_picture;
    // These are physical picture dimensions, excluding PAL blanking.
    if (size(2560, 1440, 352, 224, false, Fit) != std::pair{1920, 1440} ||
        size(2560, 1440, 352, 224, false, Integer4x3) != std::pair{1792, 1344} ||
        size(2560, 1440, 352, 224, false, SquarePixels) != std::pair{2112, 1344} ||
        size(2560, 1440, 352, 448, false, Integer4x3) != std::pair{1792, 1344} ||
        size(2560, 1440, 704, 224, false, Integer4x3) != std::pair{1792, 1344} ||
        size(1000, 1440, 352, 224, false, Integer4x3) != std::pair{896, 672} ||
        size(2560, 1440, 352, 224, true, Integer4x3) != std::pair{1707, 1120} ||
        size(201, 100, 352, 224, false, Integer4x3) != std::pair{133, 100} ||
        size(2560, 1440, 352, 224, false, SquarePixelsFit) != std::pair{2263, 1440} ||
        size(2560, 1440, 640, 480, false, SquarePixelsFit) != std::pair{1920, 1440} ||
        size(2560, 1440, 352, 224, true, SquarePixelsFit) != std::pair{1980, 1260} ||
        from_setting("square-fit") != SquarePixelsFit ||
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
    if (!check_pvm(filter, source) || !check_lottes_lite(filter, source, sw, sh) || !check_native_grid(filter)) return 1;
    for (auto mode : {crt::Mode::Lottes, crt::Mode::Royale}) {
        std::fill(output.begin(), output.end(), guard);
        filter.render(mode, source.data(), sw, sh, output.data(), w, h, pitch, false, 320, 0);
        int sum = 0, worst = 0;
        for (auto p : golden) {
            auto actual = output[p.y * pitch + p.x];
            auto expected = mode == crt::Mode::Lottes ?
                native_lottes(source, sw, sh, w, h, p.x, p.y, 320) : p.royale;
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
