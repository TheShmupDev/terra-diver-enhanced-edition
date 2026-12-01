// The fixed CRT Royale passes are derived from crt-royale-reshade (GPL-2.0-or-later).
// See licenses/CRT-filters.txt for authorship, sources and license terms.
#include "crt_filter_state.h"
#include "quake_royale.h"

namespace crt {
static_assert(quake::beam_shape_mode == 2 && quake::scanline_thickness == 4 && quake::mask_type == 3 &&
              quake::mask_size_param == 1 && quake::enable_interlacing == 0 &&
              quake::geom_mode_runtime == 0 && quake::rec709_decode_enabled &&
              quake::rec709_encode_enabled && quake::preblur_sampling_radius[0] == 1 &&
              quake::preblur_sampling_radius[1] == 0);

RGB Filter::State::beam(int x, int y) const {
    auto& b = beams[size_t((y + screen_y % 4) / 4) * raster_width + x];
    int phase = (y + screen_y) % 4;
    return (phase == 1 || phase == 2) ? b.inner : b.outer;
}

void Filter::State::setup_royale() {
    int low_w = (raster_width + screen_x % 4 + 3) / 4;
    int low_h = (raster_height + screen_y % 4 + 3) / 4;
    bloom_approximation.resize(low_w, low_h);
    diffuse.resize(low_w, low_h);
    intermediate.resize(low_w, low_h);
    beams.resize(size_t(low_h) * raster_width);
    for (int phase = 0; phase < 2; ++phase) {
        // ReShade stores the beam distribution in a bilinearly sampled
        // 1024 x 120 RGB10A2 texture. The four output phases hit exact rows.
        std::array<float, 1024> distribution{};
        for (int i = 1; i < 1024; ++i) {
            double c = (i - 0.5) / 1024;
            double alpha =
                std::sqrt(2.) * (quake::gaussian_beam_min_sigma +
                                 (quake::gaussian_beam_max_sigma - quake::gaussian_beam_min_sigma) *
                                     std::pow(c, quake::gaussian_beam_spot_power));
            double beta = quake::gaussian_beam_min_shape +
                          (quake::gaussian_beam_max_shape - quake::gaussian_beam_min_shape) *
                              std::pow(c, quake::gaussian_beam_shape_power);
            double gamma_arg = 1 / beta;
            double gamma = std::pow((gamma_arg + 0.5 + 1.12906830989) / std::exp(1.), gamma_arg + 0.5) *
                           (0.81091193096 + 0.48083546051 / (gamma_arg + 1)) * beta;
            double dist = phase ? 0.25 : 0.75;
            float beam = float(c * beta / (2 * alpha * gamma) * std::exp(-std::pow(dist / alpha, beta)));
            distribution[i] = std::round(unit(beam) * 1023) / 1023;
        }
        for (int i = 0; i <= 12 * 255; ++i) {
            // Three horizontal preblur taps averaged over the sampled output rows.
            float c = i / (12 * 255.f);
            c = c < 0.081f ? c / 4.5f : std::pow((c + 0.099f) / 1.099f, 1 / 0.45f);
            auto s = sample(c * 1024 - 0.5f, 1024);
            beam_lut[phase][i] = distribution[s.a] + s.fraction * (distribution[s.b] - distribution[s.a]);
        }
    }
    // Preserve the physical pitch of the reference 2560-wide Quake setup
    // inside a letterboxed viewport and at every other window size.
    constexpr float triad = 2560.f / quake::mask_num_triads_across;
    float sigma =
        std::max(0.01f, -0.05168f + triad * (0.6113f - 1.122f * std::sqrt(0.000416f + 1 / 256.f)));
    bloom = Kernel(sigma, 21);
    size_t ring = 2 * bloom.weights.size() - 1;
    bloom_rows.resize(workers.count());
    for (auto& rows : bloom_rows) {
        rows.raw.resize(raster_width);
        rows.sum.resize(raster_width);
        rows.low_row.resize(bloom_approximation.width);
        rows.blurred.resize(ring * raster_width);
        rows.residual.resize(ring * raster_width);
    }
    center =
        std::min(std::exp(std::exp(0.34834841246f / (sigma - 0.08605872607f))), 0.39933457634f / sigma);
    columns.resize(raster_width);
    float aspect_x = raster_width / std::hypot(float(raster_width), float(raster_height));
    auto nearest = [&](int x) {
        return clip(int((clip(x, raster_width) + 0.5) * source_width / raster_width), source_width);
    };
    for (int x = 0; x < raster_width; ++x) {
        float u = (x + 0.5f) / raster_width;
        // The preset moves green by half a triad. All three centres coincide.
        static_assert(0.75 + quake::phosphor_offset_x[1] * 0.5 == 0.25 &&
                      quake::phosphor_offset_x[0] == 0 && quake::phosphor_offset_x[2] == 0);
        float theta = triangle((x + screen_x + 0.5f) / triad - 0.25f);
        float p = 1 / std::expm1(quake::phosphor_thickness[0]);
        float alpha = std::exp((theta - 0.5f) * quake::phosphor_sharpness[0]);
        columns[x] = {nearest(x - 1),
                      nearest(x),
                      nearest(x + 1),
                      std::sqrt(alpha / (alpha + p)),
                      float(std::max(0., 1 - std::min(u, 1 - u) * aspect_x / quake::border_size)),
                      sample((x + screen_x % 4 + 0.5f) / 4 - 0.5f, low_w)};
    }
}

void Filter::State::prepare_royale(const uint32_t* source) {
    workers.render(int(beams.size() / raster_width), [&](int from, int to) {
        for (int group = from; group < to; ++group) {
            auto source_y = [&](int y) {
                return int((clip(y, raster_height) + 0.5) * source_height / raster_height);
            };
            int start = 4 * group - screen_y % 4;
            auto row = [&](int offset) { return source + size_t(source_y(start + offset)) * source_width; };
            const auto* a = row(1);
            const auto* b = row(2);
            // In a small viewport, integrate the full beam footprint so thin
            // source features between beam centres still contribute light.
            bool integrate = raster_height < 4 * source_height;
            const auto* c = integrate ? row(0) : a;
            const auto* d = integrate ? row(3) : b;
            for (int x = 0; x < raster_width; ++x) {
                auto& col = columns[x];
                auto preblur = [&](const uint32_t* pixels) {
                    return unpack(pixels[col.left]) + unpack(pixels[col.mid]) + unpack(pixels[col.right]);
                };
                RGB top = preblur(a);
                RGB bottom = a == b ? top : preblur(b);
                RGB sum = top + bottom;
                sum = sum + (c == a ? top : preblur(c)) + (d == b ? bottom : preblur(d));
                auto lookup = [&](int phase) {
                    auto& lut = beam_lut[phase];
                    return RGB{lut[int(sum.r)], lut[int(sum.g)], lut[int(sum.b)]};
                };
                beams[size_t(group) * raster_width + x] = {lookup(0), lookup(1)};
            }
        }
    });
    // Two three-tap downsampling passes, followed by the nine-tap
    // separable diffusion filter on the quarter-size beam image.
    workers.render(bloom_approximation.height, [&](int from, int to) {
        // Keep the low-resolution bloom samples on fixed four-pixel bins
        // even at odd viewport sizes. Clamp the two partial edge bins.
        auto vertical = [](const Beam& b) { return b.outer + b.inner * 2; };
        for (int y = from; y < to; ++y) {
            const auto* stripe = beams.data() + size_t(y) * raster_width;
            for (int x = 0; x < bloom_approximation.width; ++x) {
                int left = 4 * x - screen_x % 4;
                auto tap = [&](int dx) { return vertical(stripe[clip(left + dx, raster_width)]); };
                bloom_approximation.row(y)[x] = (tap(0) + tap(3) + (tap(1) + tap(2)) * 2) * (1 / 18.f);
            }
        }
    });
    workers.render(bloom_approximation.height, [&](int from, int to) {
        for (int y = from; y < to; ++y) {
            auto* row = intermediate.row(y);
            for (int x = 0; x < bloom_approximation.width; ++x)
                row[x] = bloom_approximation.row(y)[x] * scatter.weights[0];
            for (int k = 1; k < int(scatter.weights.size()); ++k) {
                auto* a = bloom_approximation.row(clip(y - k, bloom_approximation.height));
                auto* b = bloom_approximation.row(clip(y + k, bloom_approximation.height));
                for (int x = 0; x < bloom_approximation.width; ++x)
                    row[x] = row[x] + (a[x] + b[x]) * scatter.weights[k];
            }
            scatter.horizontal(row, diffuse.row(y), bloom_approximation.width);
        }
    });
}
void Filter::State::bloom_stripe(int stripe, uint32_t* output, int pitch) {
    const int stripes = int(bloom_rows.size());
    int from = raster_height * stripe / stripes, to = raster_height * (stripe + 1) / stripes;
    if (from == to)
        return;
    int radius = int(bloom.weights.size()) - 1, ring = 2 * radius + 1;
    auto& [raw, blurred, residual, sum, low_row] = bloom_rows[stripe];
    auto low_sample = [&](int x) {
        auto s = columns[x].low;
        return mix(low_row[s.a], low_row[s.b], s.fraction);
    };
    auto slot = [&](int y) { return ((y % ring) + ring) % ring; };
    constexpr float amplify = (255.f / 53) * 2 * quake::levels_contrast;
    const float inv_center_delta = 1 / (center == 1 ? 1e-6f : 1 - center);
    auto bright = [&](float i, float area) {
        float excess = i + std::max(0.f, area - i * center) - 1;
        float spill = std::clamp(excess * inv_center_delta, 0.f, i);
        return float(quake::bloom_excess * i + (1 - quake::bloom_excess) * spill);
    };
    for (int row = from - radius; row < to + radius; ++row) {
        int y = clip(row, raster_height), at = slot(row);
        auto sy = sample((y + screen_y % 4 + 0.5f) / 4 - 0.5f,
                         bloom_approximation.height);
        bloom_approximation.interpolate_row(sy, low_row.data());
        for (int x = 0; x < raster_width; ++x) {
            RGB i = beam(x, y) * (columns[x].mask * amplify);
            RGB area = low_sample(x) * quake::levels_contrast;
            raw[x] = {bright(i.r, area.r), bright(i.g, area.g), bright(i.b, area.b)};
            residual[size_t(at) * raster_width + x] = i - raw[x];
        }
        bloom.horizontal(raw.data(), blurred.data() + size_t(at) * raster_width, raster_width);
        int out = row - radius;
        if (out < from)
            continue;
        auto* base = blurred.data() + size_t(slot(out)) * raster_width;
        for (int x = 0; x < raster_width; ++x)
            sum[x] = base[x] * bloom.weights[0];
        for (int k = 1; k <= radius; ++k) {
            auto* a = blurred.data() + size_t(slot(out - k)) * raster_width;
            auto* b = blurred.data() + size_t(slot(out + k)) * raster_width;
            for (int x = 0; x < raster_width; ++x)
                sum[x] = sum[x] + (a[x] + b[x]) * bloom.weights[k];
        }
        float v = (out + 0.5f) / raster_height;
        float edge_y =
            std::max(0., 1 - std::min(v, 1 - v) *
                                 (raster_height / std::hypot(float(raster_width), float(raster_height))) /
                                 quake::border_size);
        sy = sample((out + screen_y % 4 + 0.5f) / 4 - 0.5f, bloom_approximation.height);
        diffuse.interpolate_row(sy, low_row.data());
        for (int x = 0; x < raster_width; ++x) {
            RGB c = mix(residual[size_t(slot(out)) * raster_width + x] + sum[x],
                        low_sample(x) * quake::levels_contrast, quake::diffusion_weight);
            if (columns[x].border > 0 || edge_y > 0) {
                float border = std::max(0.f, 1 - std::hypot(columns[x].border, edge_y));
                c = c * std::min(1.f, float(quake::border_compress) * border * border);
            }
            output[size_t(out) * pitch + x] = pack(c, encoder);
        }
    }
}
void Filter::State::royale(const uint32_t* source, uint32_t* output, int pitch) {
    prepare_royale(source);
    workers.render(int(bloom_rows.size()), [&](int first, int last) {
        for (int stripe = first; stripe < last; ++stripe)
            bloom_stripe(stripe, output, pitch);
    });
}

} // namespace crt
