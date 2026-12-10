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

void Filter::State::setup_royale() {
    int low_w = (raster_width + screen_x % 4 + 3) / 4;
    int low_h = (raster_height + screen_y % 4 + 3) / 4;
    bloom_approximation.resize(low_w, low_h);
    diffuse.resize(low_w, low_h);
    intermediate.resize(low_w, low_h);
    beams.resize(raster_width, raster_height);
    for (int phase = 0; phase <= beam_phases / 2; ++phase) {
        // ReShade stores the beam distribution in a bilinearly sampled
        // 1024 x 120 RGB10A2 texture. Sample the profile in source-line units.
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
            double dist = 2.0 * phase / beam_phases;
            float beam = float(c * beta / (2 * alpha * gamma) * std::exp(-std::pow(dist / alpha, beta)));
            distribution[i] = std::round(unit(beam) * 1023) / 1023;
        }
        for (int i = 0; i <= 3 * 255; ++i) {
            // Three horizontal preblur taps on this source line.
            float c = i / (3 * 255.f);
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
    // Contiguous output pixels frequently select the same three source
    // columns (especially 4K Fit). Those columns have identical inputs
    // to the per-line beam LUT, so evaluate once and fill the entire span.
    royale_spans.clear();
    for (int x = 0; x < raster_width; ++x) {
        const auto [left, mid, right, mask, border, low] = columns[x];
        if (royale_spans.empty() || royale_spans.back().left != left ||
            royale_spans.back().mid != mid || royale_spans.back().right != right)
            royale_spans.push_back({x + 1, left, mid, right});
        else
            royale_spans.back().end = x + 1;
    }
    royale_preblur.resize(royale_spans.size() * source_height);

    // The vignette depends only on the viewport dimensions. Keep a shared
    // horizontal row for the middle, and cache the few top/bottom edge rows.
    // Negative factors mean the shader has no border at that pixel.
    royale_border_factors.clear();
    royale_border_rows.resize(raster_height);
    const auto border_row = [&](float edge_y) {
        const auto index = static_cast<int>(royale_border_factors.size());
        for (const auto& column : columns) {
            float factor = -1.f;
            if (column.border > 0 || edge_y > 0) {
                const float edge = std::max(0.f, 1 - std::hypot(column.border, edge_y));
                factor = std::min(1.f, float(quake::border_compress) * edge * edge);
            }
            royale_border_factors.push_back(factor);
        }
        return index;
    };
    const int middle = border_row(0.f);
    for (int y = 0; y < raster_height; ++y) {
        const float v = (y + 0.5f) / raster_height;
        const float edge_y =
            std::max(0., 1 - std::min(v, 1 - v) *
                                 (raster_height / std::hypot(float(raster_width), float(raster_height))) /
                                 quake::border_size);
        royale_border_rows[y] = edge_y > 0 ? border_row(edge_y) : middle;
    }
}

void Filter::State::prepare_royale(const uint32_t* source) {
    workers.render(source_height, [&](int from, int to) {
        for (int y = from; y < to; ++y) {
            const auto* row = source + size_t(y) * source_width;
            auto* sums = royale_preblur.data() + size_t(y) * royale_spans.size();
            for (size_t span = 0; span < royale_spans.size(); ++span) {
                const auto& col = royale_spans[span];
                RGB sum = unpack(row[col.left]) + unpack(row[col.mid]) + unpack(row[col.right]);
                sums[span] = {uint16_t(sum.r), uint16_t(sum.g), uint16_t(sum.b)};
            }
        }
    });
    workers.render(raster_height, [&](int from, int to) {
        for (int y = from; y < to; ++y) {
            auto* out = beams.row(y);
            for (int i = 0; i < taps_per_pixel; ++i) {
                auto [line, phase] = beam_taps[size_t(y) * taps_per_pixel + i];
                const auto& lut = beam_lut[std::abs(phase - beam_phases / 2)];
                const auto* row = royale_preblur.data() + size_t(line) * royale_spans.size();
                int x = 0;
                for (size_t span = 0; span < royale_spans.size(); ++span) {
                    const auto rgb = row[span];
                    const RGB beam{lut[rgb[0]], lut[rgb[1]], lut[rgb[2]]};
                    const int end = royale_spans[span].end;
                    if (taps_per_pixel == 1) std::fill(out + x, out + end, beam);
                    else if (i == 0) std::fill(out + x, out + end, RGB{} + beam * (1.f / taps_per_pixel));
                    else for (int col = x; col < end; ++col) out[col] = out[col] + beam * (1.f / taps_per_pixel);
                    x = end;
                }
            }
        }
    });
    // Two three-tap downsampling passes, followed by the nine-tap
    // separable diffusion filter on the quarter-size beam image.
    workers.render(bloom_approximation.height, [&](int from, int to) {
        // Keep the low-resolution bloom samples on fixed four-pixel bins
        // even at odd viewport sizes. Clamp the two partial edge bins.
        for (int y = from; y < to; ++y) {
            int top = 4 * y - screen_y % 4;
            const auto* a = beams.row(clip(top, raster_height));
            const auto* b = beams.row(clip(top + 1, raster_height));
            const auto* c = beams.row(clip(top + 2, raster_height));
            const auto* d = beams.row(clip(top + 3, raster_height));
            for (int x = 0; x < bloom_approximation.width; ++x) {
                int left = 4 * x - screen_x % 4;
                auto tap = [&](int dx) {
                    int col = clip(left + dx, raster_width);
                    return a[col] + (b[col] + c[col]) * 2 + d[col];
                };
                bloom_approximation.row(y)[x] = (tap(0) + tap(3) + (tap(1) + tap(2)) * 2) * (1 / 36.f);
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
            RGB i = beams.row(y)[x] * (columns[x].mask * amplify);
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
        const auto* edge = royale_border_factors.data() + royale_border_rows[out];
        sy = sample((out + screen_y % 4 + 0.5f) / 4 - 0.5f, bloom_approximation.height);
        diffuse.interpolate_row(sy, low_row.data());
        for (int x = 0; x < raster_width; ++x) {
            RGB c = mix(residual[size_t(slot(out)) * raster_width + x] + sum[x],
                        low_sample(x) * quake::levels_contrast, quake::diffusion_weight);
            if (edge[x] >= 0.f)
                c = c * edge[x];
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
