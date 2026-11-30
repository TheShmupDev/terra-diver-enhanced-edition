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
    auto& b = beams[size_t(y / 4) * raster_width + x];
    return (y % 4 == 1 || y % 4 == 2) ? b.inner : b.outer;
}

void Filter::State::setup_royale() {
    int low_w = std::max(1, raster_width / 4), low_h = std::max(1, raster_height / 4);
    bloom_approximation.resize(low_w, low_h);
    diffuse.resize(low_w, low_h);
    intermediate.resize(low_w, low_h);
    beams.resize(size_t(source_height) * raster_width);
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
        for (int i = 0; i <= 3 * 255; ++i) {
            // The three horizontal preblur taps all belong to this source line.
            float c = i / (3 * 255.f);
            c = c < 0.081f ? c / 4.5f : std::pow((c + 0.099f) / 1.099f, 1 / 0.45f);
            auto s = sample(c * 1024 - 0.5f, 1024);
            beam_lut[phase][i] = distribution[s.a] + s.fraction * (distribution[s.b] - distribution[s.a]);
        }
    }
    float triad = float(raster_width) / source_width;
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
        float theta = triangle((x + 0.5f) / triad - 0.25f);
        float p = 1 / std::expm1(quake::phosphor_thickness[0]);
        float alpha = std::exp((theta - 0.5f) * quake::phosphor_sharpness[0]);
        columns[x] = {nearest(x - 1),
                      nearest(x),
                      nearest(x + 1),
                      std::sqrt(alpha / (alpha + p)),
                      float(std::max(0., 1 - std::min(u, 1 - u) * aspect_x / quake::border_size)),
                      sample(u * low_w - 0.5f, low_w)};
    }
}

void Filter::State::prepare_royale(const uint32_t* source) {
    workers.render(source_height, [&](int from, int to) {
        for (int group = from; group < to; ++group) {
            auto* row = source + size_t(group) * source_width;
            for (int x = 0; x < raster_width; ++x) {
                auto& col = columns[x];
                RGB sum = unpack(row[col.left]) + unpack(row[col.mid]) + unpack(row[col.right]);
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
        if (raster_width == 4 * bloom_approximation.width &&
            raster_height == 4 * bloom_approximation.height) {
            // At these sample centres the two linear three-tap passes
            // reduce to weights 1,2,2,1 in each direction.
            auto vertical = [](const Beam& b) { return b.outer + b.inner * 2; };
            for (int y = from; y < to; ++y) {
                auto* stripe = &beams[size_t(y) * raster_width];
                for (int x = 0; x < bloom_approximation.width; ++x) {
                    auto* b = stripe + 4 * x;
                    bloom_approximation.row(y)[x] =
                        (vertical(b[0]) + vertical(b[3]) + (vertical(b[1]) + vertical(b[2])) * 2) *
                        (1 / 18.f);
                }
            }
            return;
        }
        for (int y = from; y < to; ++y)
            for (int x = 0; x < bloom_approximation.width; ++x) {
                RGB total{};
                for (int dy = -1; dy <= 1; ++dy) {
                    auto yy = sample((y + 0.5f) * raster_height / bloom_approximation.height - 0.5f + dy,
                                     raster_height);
                    for (int dx = -1; dx <= 1; ++dx) {
                        auto xx = sample((x + 0.5f) * raster_width / bloom_approximation.width - 0.5f + dx,
                                         raster_width);
                        total =
                            total + mix(mix(beam(xx.a, yy.a), beam(xx.b, yy.a), xx.fraction),
                                        mix(beam(xx.a, yy.b), beam(xx.b, yy.b), xx.fraction), yy.fraction);
                    }
                }
                bloom_approximation.row(y)[x] = total * (1 / 9.f);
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
void Filter::State::bloom_stripe(int stripe) {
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
        auto sy = sample((y + 0.5f) * bloom_approximation.height / raster_height - 0.5f,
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
        sy = sample(v * bloom_approximation.height - 0.5f, bloom_approximation.height);
        diffuse.interpolate_row(sy, low_row.data());
        for (int x = 0; x < raster_width; ++x) {
            RGB c = mix(residual[size_t(slot(out)) * raster_width + x] + sum[x],
                        low_sample(x) * quake::levels_contrast, quake::diffusion_weight);
            if (columns[x].border > 0 || edge_y > 0) {
                float border = std::max(0.f, 1 - std::hypot(columns[x].border, edge_y));
                c = c * std::min(1.f, float(quake::border_compress) * border * border);
            }
            raster.row(out)[x] = {unit(c.r), unit(c.g), unit(c.b)};
        }
    }
}
void Filter::State::royale(const uint32_t* source) {
    prepare_royale(source);
    workers.render(int(bloom_rows.size()), [&](int first, int last) {
        for (int stripe = first; stripe < last; ++stripe)
            bloom_stripe(stripe);
    });
}

} // namespace crt
