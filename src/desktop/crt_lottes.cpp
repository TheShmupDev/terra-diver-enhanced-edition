// The Lottes Fast scaler is based on Timothy Lottes' public-domain CRTS.
// See licenses/CRT-filters.txt for authorship, sources and license terms.
#include "crt_filter_state.h"

namespace crt {
namespace {
constexpr RGB mean_grille{5.f / 6, 5.f / 6, 5.f / 6};
constexpr RGB grille[] = {{0.5f, 1, 1}, {1, 0.5f, 1}, {1, 1, 0.5f}};
RGB integer_grille(int x, int scale) {
    if (scale < 3)
        return mean_grille;
    // Integrate all three stripes across one source dot, including scales
    // such as 4x where a stripe boundary cuts through a display pixel.
    float left = 3.f * (x % scale) / scale, right = 3.f * (x % scale + 1) / scale;
    auto channel = [&](float stripe) {
        float overlap = std::max(0.f, std::min(right, stripe + 1) - std::max(left, stripe));
        return 1 - 0.5f * overlap / (right - left);
    };
    return {channel(0), channel(1), channel(2)};
}
float lottes_beam_average(double distance, int scale) {
    // Integral of the Lottes raised cosine over one output pixel.
    auto integral = [](double d) {
        constexpr double frequency = 1.5 * 3.141592653589793;
        d = std::clamp(d, -2. / 3, 2. / 3);
        return 0.5 * (d + std::sin(frequency * d) / frequency);
    };
    double half = 0.5 / scale;
    return float(scale * (integral(distance + half) - integral(distance - half)));
}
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
        auto cosine = [](float f) {
            return 0.5f + 0.5f * std::cos(std::min(0.5f, f * 0.75f) * 6.283185307f);
        };
        scan[i] = {cosine(f), cosine(1 - f)};
    }
    if (integer_scale_x) {
        lottes_columns.resize(raster_width);
        for (int x = 0; x < raster_width; ++x) {
            double px = (x + 0.5) / integer_scale_x - 0.5;
            int left = int(std::floor(px));
            lottes_columns[x] = {left + 1, int((px - left) * phases + 0.5),
                                 integer_grille(x, integer_scale_x)};
        }
        if (integer_scale_x == 1)
            lottes_weights[0] = {0, 1, 0, 0};
        lottes_rows.resize(raster_height);
        for (int y = 0; y < raster_height; ++y) {
            // Put the beam centre on a real output row for even scales.
            // At 2x a centre between rows gives both pixels the same light.
            double py = double(y - (integer_scale_y - 1) / 2) / integer_scale_y;
            int top = int(std::floor(py));
            double f = py - top;
            lottes_rows[y] = {(top + 1) * linear_source.width,
                              integer_scale_y == 1
                                  ? std::array<float, 2>{2.f / 3, 0}
                                  : std::array<float, 2>{lottes_beam_average(f, integer_scale_y),
                                                         lottes_beam_average(1 - f, integer_scale_y)}};
        }
        return;
    }
    lottes_pixels.resize(size_t(raster_width) * raster_height);
    workers.render(raster_height, [&](int from, int to) {
        for (int y = from; y < to; ++y)
            for (int x = 0; x < raster_width; ++x) {
                float u = 2 * (x + 0.5f) / raster_width - 1, v = 2 * (y + 0.5f) / raster_height - 1;
                float warped_u = u * (1 + v * v * 0.02f), warped_v = v * (1 + u * u * 0.015f);
                float corner = 1 - (1 - unit(warped_u * warped_u)) * (1 - unit(warped_v * warped_v));
                float vignette = unit((1 - corner * 1.001f) * source_height);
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
void Filter::State::lottes_integer(uint32_t* output, int pitch) {
    if (!output)
        raster.resize(raster_width, raster_height);
    workers.render(raster_height, [&](int from, int to) {
        for (int y = from; y < to; ++y) {
            const auto& row = lottes_rows[y];
            for (int x = 0; x < raster_width; ++x) {
                const auto& col = lottes_columns[x];
                RGB c = lottes_tone(lottes_sample(row.offset + col.texel, col.phase, row.beam) * col.mask);
                if (output)
                    output[size_t(y) * pitch + x] = pack(c, encoder);
                else
                    raster.row(y)[x] = c;
            }
        }
    });
}
void Filter::State::lottes_tv(int width) {
    // Fade the coloured grille as its pitch drops below three display pixels.
    float strength = unit(float(width) / source_width - 2);
    RGB mask[3];
    for (int i = 0; i < 3; ++i)
        mask[i] = mix(mean_grille, grille[i], strength);
    workers.render(raster_height, [&](int from, int to) {
        for (int y = from; y < to; ++y) {
            for (int x = 0; x < raster_width; ++x) {
                const auto& pixel = lottes_pixels[size_t(y) * raster_width + x];
                RGB c = lottes_sample(pixel.texel, pixel.horizontal, scan[pixel.vertical]) * pixel.vignette;
                raster.row(y)[x] = lottes_tone(c * mask[x % 3]);
            }
        }
    });
}

} // namespace crt
