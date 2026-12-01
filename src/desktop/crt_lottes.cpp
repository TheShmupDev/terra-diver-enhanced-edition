// The Lottes Fast scaler is based on Timothy Lottes' public-domain CRTS.
// See licenses/CRT-filters.txt for authorship, sources and license terms.
#include "crt_filter_state.h"

namespace crt {
namespace {
constexpr RGB grille[] = {{0.5f, 1, 1}, {1, 0.5f, 1}, {1, 1, 0.5f}};
RGB lottes_tone(RGB c) {
    constexpr float mid = 0.18f / (0.75f * 0.875f);
    constexpr float tone_y = (mid - 0.18f) / (0.82f * mid), tone_z = 1 - tone_y;
    return c * (1 / (std::max({c.r, c.g, c.b}) * tone_y + tone_z));
}

} // namespace

void Filter::State::setup_lottes() {
    linear_source.resize(source_width + 4, source_height + 2);
    for (int i = 0; i < 256; ++i) {
        float c = i / 255.f;
        linear[i] = c <= 0.04045f ? c / 12.92f : std::pow((c + 0.055f) / 1.055f, 2.4f);
    }
    for (int i = 0; i <= phases; ++i) {
        float f = float(i) / phases, sum = 0;
        for (int k = 0; k < 4; ++k) {
            float d = 1 + f - k;
            sum += lottes_weights[i][k] = std::exp2(-2.5f * d * d);
        }
        for (auto& weight : lottes_weights[i])
            weight /= sum;
    }
    if (flat && source_width == raster_width)
        lottes_weights[0] = {0, 1, 0, 0};
    lottes_pixels.resize(size_t(raster_width) * raster_height);
    workers.render(raster_height, [&](int from, int to) {
        for (int y = from; y < to; ++y)
            for (int x = 0; x < raster_width; ++x) {
                float u = 2 * (x + 0.5f) / raster_width - 1, v = 2 * (y + 0.5f) / raster_height - 1;
                float warped_u = flat ? u : u * (1 + v * v * 0.02f);
                float warped_v = flat ? v : v * (1 + u * u * 0.015f);
                float corner = 1 - (1 - unit(warped_u * warped_u)) * (1 - unit(warped_v * warped_v));
                float vignette = flat ? 1.f : unit((1 - corner * 1.001f) * source_height);
                float px = unit((warped_u + 1) * 0.5f) * source_width - 0.5f,
                      py = unit((warped_v + 1) * 0.5f) * source_height - 0.5f;
                int left = int(std::floor(px)), top = int(std::floor(py));
                lottes_pixels[size_t(y) * raster_width + x] = {
                    (top + 1) * linear_source.width + left + 1, uint16_t((px - left) * phases + 0.5f),
                    uint16_t((py - top) * phases + 0.5f), vignette};
            }
    });
}

void Filter::State::read_lottes_source(const uint32_t* source) {
    workers.render(source_height, [&](int from, int to) {
        for (int y = from; y < to; ++y) {
            RGB* in = linear_source.row(y + 1) + 2;
            for (int x = 0; x < source_width; ++x) {
                uint32_t c = source[size_t(y) * source_width + x];
                in[x] = {linear[(c >> 16) & 255], linear[(c >> 8) & 255], linear[c & 255]};
            }
            in[-2] = in[-1] = in[0];
            in[source_width] = in[source_width + 1] = in[source_width - 1];
        }
    });
    std::copy_n(linear_source.row(1), linear_source.width, linear_source.row(0));
    std::copy_n(linear_source.row(source_height), linear_source.width,
                linear_source.row(source_height + 1));
}
RGB Filter::State::lottes_sample(int texel, int horizontal_phase,
                                 const std::array<float, 2>& weights) const {
    const auto& k = lottes_weights[horizontal_phase];
    const auto* a = linear_source.pixels.data() + texel;
    const auto* b = a + linear_source.width;
    RGB first = a[0] * k[0] + a[1] * k[1] + a[2] * k[2] + a[3] * k[3];
    RGB second = b[0] * k[0] + b[1] * k[1] + b[2] * k[2] + b[3] * k[3];
    return first * weights[0] + second * weights[1];
}
void Filter::State::lottes(uint32_t* output, int pitch) {
    // A four-display-row beam and a three-display-column grille. Curvature
    // and source interpolation affect the picture underneath this grid.
    std::array<float, 4> beam;
    auto cosine = [](float f) {
        return 0.5f + 0.5f * std::cos(std::min(0.5f, f * 0.75f) * 6.283185307f);
    };
    for (int i = 0; i < 4; ++i) {
        float distance = std::abs((i + 0.5f) / 4 - 0.5f);
        beam[i] = cosine(distance) + cosine(1 - distance);
    }
    workers.render(raster_height, [&](int from, int to) {
        for (int y = from; y < to; ++y) {
            float light = beam[(y + screen_y) % 4];
            for (int x = 0; x < raster_width; ++x) {
                const auto& p = lottes_pixels[size_t(y) * raster_width + x];
                float f = float(p.vertical) / phases;
                RGB c = lottes_sample(p.texel, p.horizontal, {1 - f, f});
                RGB mask = grille[(x + screen_x) % 3];
                output[size_t(y) * pitch + x] = pack(lottes_tone(c * mask * (p.vignette * light)), encoder);
            }
        }
    });
}

} // namespace crt
