// The Lottes Fast scaler is based on Timothy Lottes' public-domain CRTS.
// The fixed CRT Royale passes are derived from crt-royale-reshade (GPL-2.0-or-later).
// See licenses/CRT-filters.txt for authorship, sources and license terms.
#include "crt_filters.h"
#include "quake_royale.h"
#include "../scanlines.h"
#include <array>
#include <cmath>

namespace crt {
namespace {
struct RGB {
    float r, g, b;
    RGB operator+(RGB o) const { return {r + o.r, g + o.g, b + o.b}; }
    RGB operator-(RGB o) const { return {r - o.r, g - o.g, b - o.b}; }
    RGB operator*(float s) const { return {r * s, g * s, b * s}; }
    RGB operator*(RGB o) const { return {r * o.r, g * o.g, b * o.b}; }
};
RGB mix(RGB a, RGB b, float k) { return a + (b - a) * k; }
float unit(float v) { return std::clamp(v, 0.f, 1.f); }
int clip(int x, int n) { return std::clamp(x, 0, n - 1); }
float triangle(float x) { return std::abs(1 - 2 * (x - std::floor(x))); }

struct Sample {
    int a, b;
    float fraction;
};
Sample sample(float coord, int size) {
    int a = int(std::floor(coord));
    return {clip(a, size), clip(a + 1, size), coord - a};
}
struct Image {
    std::vector<RGB> pixels;
    int w = 0, h = 0;
    void size(int width, int height) {
        w = width;
        h = height;
        pixels.resize(size_t(w) * h);
    }
    RGB* row(int y) { return pixels.data() + size_t(y) * w; }
    const RGB* row(int y) const { return pixels.data() + size_t(y) * w; }
    void interpolate_row(Sample y, RGB* result) const {
        auto* a = row(y.a);
        auto* b = row(y.b);
        for (int x = 0; x < w; ++x)
            result[x] = mix(a[x], b[x], y.fraction);
    }
};
// Reconstruct a line of CRT samples at display-pixel centres. Widen the
// triangle when shrinking so each pixel collects light across its footprint.
struct ResampleAxis {
    struct Span {
        int first, count;
        size_t offset;
    };
    std::vector<Span> spans;
    std::vector<float> weights;
    void setup(int input, int output) {
        spans.resize(output);
        weights.clear();
        const double scale = double(input) / output, radius = std::max(1., scale);
        for (int i = 0; i < output; ++i) {
            double center = (i + 0.5) * scale - 0.5;
            int first = clip(int(std::floor(center - radius)) + 1, input);
            int last = clip(int(std::ceil(center + radius)) - 1, input);
            spans[i] = {first, last - first + 1, weights.size()};
            float sum = 0;
            for (int j = first; j <= last; ++j) {
                float weight = float(1 - std::abs(j - center) / radius);
                weights.push_back(weight);
                sum += weight;
            }
            for (size_t k = spans[i].offset; k < weights.size(); ++k)
                weights[k] /= sum;
        }
    }
};
struct Kernel {
    std::vector<float> weights;
    Kernel() = default;
    Kernel(float sigma, int radius) {
        float sum = 0;
        for (int i = 0; i <= radius; ++i) {
            float v = std::exp(-0.5f * i * i / (sigma * sigma));
            if (v < 1.f / 65535)
                break;
            weights.push_back(v);
            sum += i == 0 ? v : 2 * v;
        }
        for (auto& v : weights)
            v /= sum;
    }
    void horizontal(const RGB* in, RGB* out, int w) const {
        for (int x = 0; x < w; ++x)
            out[x] = in[x] * weights[0];
        for (int i = 1; i < int(weights.size()); ++i) {
            for (int x = 0; x < w; ++x)
                out[x] = out[x] + (in[clip(x - i, w)] + in[clip(x + i, w)]) * weights[i];
        }
    }
};
constexpr int levels = 4096;
using Encoder = std::array<uint8_t, levels + 1>;
uint32_t pack(RGB v, const Encoder& lut) {
    auto channel = [&](float c) { return uint32_t(lut[int(unit(c) * levels + 0.5f)]); };
    return (channel(v.r) << 16) | (channel(v.g) << 8) | channel(v.b);
}
RGB unpack(uint32_t c) { return {float((c >> 16) & 255), float((c >> 8) & 255), float(c & 255)}; }
float srgb(float x) { return x < 0.0031308f ? 12.92f * x : 1.055f * std::pow(x, 1 / 2.4f) - 0.055f; }
float rec709(float x) { return x < 0.018f ? 4.5f * x : 1.099f * std::pow(x, 0.45f) - 0.099f; }
struct LottesPixel {
    int texel;
    uint16_t horizontal, vertical;
    float vignette;
};
struct LottesColumn {
    int texel, phase;
    RGB mask;
};
struct LottesRow {
    int offset;
    std::array<float, 2> beam;
};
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
constexpr int phases = 512;
struct RoyaleColumn {
    int left, mid, right;
    float mask, border;
    Sample low;
};
struct BloomRows {
    std::vector<RGB> raw, blurred, residual, sum, low_row;
};
struct Beam {
    RGB outer, inner;
};
static_assert(quake::beam_shape_mode == 2 && quake::scanline_thickness == 4 && quake::mask_type == 3 &&
              quake::mask_size_param == 1 && quake::enable_interlacing == 0 && quake::geom_mode_runtime == 0 &&
              quake::rec709_decode_enabled && quake::rec709_encode_enabled &&
              quake::preblur_sampling_radius[0] == 1 && quake::preblur_sampling_radius[1] == 0);
} // namespace

struct Filter::State {
    ScanlineWorkers workers{12};
    int sw = 0, sh = 0, w = 0, h = 0;
    Mode mode = Mode::Lottes;
    Encoder encoder{};
    std::array<float, 256> linear{};
    std::vector<LottesPixel> lottes_pixels;
    std::vector<LottesColumn> lottes_columns;
    std::vector<LottesRow> lottes_rows;
    int integer_x = 0, integer_y = 0;
    std::array<std::array<float, 4>, phases + 1> lottes_weights;
    std::array<std::array<float, 2>, phases + 1> scan;
    Image linear_source;
    Image raster, resized_rows;
    ResampleAxis horizontal, vertical;
    int output_w = 0, output_h = 0;
    std::array<std::array<float, 3 * 255 + 1>, 2> beam_lut{};
    std::vector<RoyaleColumn> columns;
    std::vector<Beam> beams;
    Image approx, diffuse, intermediate;
    Kernel bloom, scatter{1.7533203125f, 4};
    std::vector<BloomRows> bloom_rows;
    float center = 0;

    void setup(Mode m, int src_w, int src_h, int sx, int sy) {
        mode = m;
        sw = src_w;
        sh = src_h;
        integer_x = sx;
        integer_y = sy;
        w = (sx ? sx : 3) * sw;
        h = (sy ? sy : 4) * sh;
        if (!sx)
            raster.size(w, h);
        output_w = output_h = 0;
        for (int i = 0; i <= levels; ++i) {
            float c = float(i) / levels;
            encoder[i] = uint8_t(std::lround(255 * (m == Mode::Lottes ? srgb(c) : rec709(c))));
        }
        if (m == Mode::Lottes) {
            linear_source.size(sw + 4, sh + 2);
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
            if (sx) {
                lottes_columns.resize(w);
                for (int x = 0; x < w; ++x) {
                    double px = (x + 0.5) / sx - 0.5;
                    int left = int(std::floor(px));
                    lottes_columns[x] = {left + 1, int((px - left) * phases + 0.5), integer_grille(x, sx)};
                }
                if (sx == 1)
                    lottes_weights[0] = {0, 1, 0, 0};
                lottes_rows.resize(h);
                for (int y = 0; y < h; ++y) {
                    // Put the beam centre on a real output row for even scales.
                    // At 2x a centre between rows gives both pixels the same light.
                    double py = double(y - (sy - 1) / 2) / sy;
                    int top = int(std::floor(py));
                    double f = py - top;
                    lottes_rows[y] = {(top + 1) * linear_source.w,
                                      sy == 1 ? std::array<float, 2>{2.f / 3, 0}
                                              : std::array<float, 2>{lottes_beam_average(f, sy),
                                                                     lottes_beam_average(1 - f, sy)}};
                }
                return;
            }
            lottes_pixels.resize(size_t(w) * h);
            workers.render(h, [&](int from, int to) {
                for (int y = from; y < to; ++y)
                    for (int x = 0; x < w; ++x) {
                        float u = 2 * (x + 0.5f) / w - 1, v = 2 * (y + 0.5f) / h - 1;
                        float warped_u = u * (1 + v * v * 0.02f), warped_v = v * (1 + u * u * 0.015f);
                        float corner = 1 - (1 - unit(warped_u * warped_u)) * (1 - unit(warped_v * warped_v));
                        float vignette = unit((1 - corner * 1.001f) * sh);
                        float px = unit((warped_u + 1) * 0.5f) * sw - 0.5f,
                              py = unit((warped_v + 1) * 0.5f) * sh - 0.5f;
                        int left = int(std::floor(px)), top = int(std::floor(py));
                        lottes_pixels[size_t(y) * w + x] = {(top + 1) * linear_source.w + left + 1,
                                                            uint16_t((px - left) * phases + 0.5f),
                                                            uint16_t((py - top) * phases + 0.5f), vignette};
                    }
            });
            return;
        }
        int low_w = std::max(1, w / 4), low_h = std::max(1, h / 4);
        approx.size(low_w, low_h);
        diffuse.size(low_w, low_h);
        intermediate.size(low_w, low_h);
        beams.resize(size_t(sh) * w);
        for (int phase = 0; phase < 2; ++phase) {
            // ReShade stores the beam distribution in a bilinearly sampled
            // 1024 x 120 RGB10A2 texture. The four output phases hit exact rows.
            std::array<float, 1024> distribution{};
            for (int i = 1; i < 1024; ++i) {
                double c = (i - 0.5) / 1024;
                double alpha = std::sqrt(2.) * (quake::gaussian_beam_min_sigma +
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
        float triad = float(w) / sw;
        float sigma = std::max(0.01f, -0.05168f + triad * (0.6113f - 1.122f * std::sqrt(0.000416f + 1 / 256.f)));
        bloom = Kernel(sigma, 21);
        size_t ring = 2 * bloom.weights.size() - 1;
        bloom_rows.resize(workers.count());
        for (auto& rows : bloom_rows) {
            rows.raw.resize(w);
            rows.sum.resize(w);
            rows.low_row.resize(approx.w);
            rows.blurred.resize(ring * w);
            rows.residual.resize(ring * w);
        }
        center = std::min(std::exp(std::exp(0.34834841246f / (sigma - 0.08605872607f))), 0.39933457634f / sigma);
        columns.resize(w);
        float aspect_x = w / std::hypot(float(w), float(h));
        auto nearest = [&](int x) { return clip(int((clip(x, w) + 0.5) * sw / w), sw); };
        for (int x = 0; x < w; ++x) {
            float u = (x + 0.5f) / w;
            // The preset moves green by half a triad. All three centres coincide.
            static_assert(0.75 + quake::phosphor_offset_x[1] * 0.5 == 0.25 && quake::phosphor_offset_x[0] == 0 &&
                          quake::phosphor_offset_x[2] == 0);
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

    void read_lottes_source(const uint32_t* src) {
        workers.render(sh, [&](int from, int to) {
            for (int y = from; y < to; ++y) {
                RGB* in = linear_source.row(y + 1) + 2;
                for (int x = 0; x < sw; ++x) {
                    uint32_t c = src[size_t(y) * sw + x];
                    in[x] = {linear[(c >> 16) & 255], linear[(c >> 8) & 255], linear[c & 255]};
                }
                in[-2] = in[-1] = in[0];
                in[sw] = in[sw + 1] = in[sw - 1];
            }
        });
        std::copy_n(linear_source.row(1), linear_source.w, linear_source.row(0));
        std::copy_n(linear_source.row(sh), linear_source.w, linear_source.row(sh + 1));
    }
    RGB lottes_sample(int texel, int horizontal_phase, const std::array<float, 2>& weights) const {
        const auto& k = lottes_weights[horizontal_phase];
        const auto* a = linear_source.pixels.data() + texel;
        const auto* b = a + linear_source.w;
        RGB first = a[0] * k[0] + a[1] * k[1] + a[2] * k[2] + a[3] * k[3];
        RGB second = b[0] * k[0] + b[1] * k[1] + b[2] * k[2] + b[3] * k[3];
        return first * weights[0] + second * weights[1];
    }
    void lottes_integer(uint32_t* dst, int pitch) {
        if (!dst)
            raster.size(w, h);
        workers.render(h, [&](int from, int to) {
            for (int y = from; y < to; ++y) {
                const auto& row = lottes_rows[y];
                for (int x = 0; x < w; ++x) {
                    const auto& col = lottes_columns[x];
                    RGB c = lottes_tone(lottes_sample(row.offset + col.texel, col.phase, row.beam) * col.mask);
                    if (dst)
                        dst[size_t(y) * pitch + x] = pack(c, encoder);
                    else
                        raster.row(y)[x] = c;
                }
            }
        });
    }
    void lottes_tv(int width) {
        // Fade the coloured grille as its pitch drops below three display pixels.
        float strength = unit(float(width) / sw - 2);
        RGB mask[3];
        for (int i = 0; i < 3; ++i)
            mask[i] = mix(mean_grille, grille[i], strength);
        workers.render(h, [&](int from, int to) {
            for (int y = from; y < to; ++y) {
                for (int x = 0; x < w; ++x) {
                    const auto& pixel = lottes_pixels[size_t(y) * w + x];
                    RGB c = lottes_sample(pixel.texel, pixel.horizontal, scan[pixel.vertical]) * pixel.vignette;
                    raster.row(y)[x] = lottes_tone(c * mask[x % 3]);
                }
            }
        });
    }

    RGB beam(int x, int y) const {
        auto& b = beams[size_t(y / 4) * w + x];
        return (y % 4 == 1 || y % 4 == 2) ? b.inner : b.outer;
    }
    void prepare_royale(const uint32_t* src) {
        workers.render(sh, [&](int from, int to) {
            for (int group = from; group < to; ++group) {
                auto* row = src + size_t(group) * sw;
                for (int x = 0; x < w; ++x) {
                    auto& col = columns[x];
                    RGB sum = unpack(row[col.left]) + unpack(row[col.mid]) + unpack(row[col.right]);
                    auto lookup = [&](int phase) {
                        auto& lut = beam_lut[phase];
                        return RGB{lut[int(sum.r)], lut[int(sum.g)], lut[int(sum.b)]};
                    };
                    beams[size_t(group) * w + x] = {lookup(0), lookup(1)};
                }
            }
        });
        // Two three-tap downsampling passes, followed by the nine-tap
        // separable diffusion filter on the quarter-size beam image.
        workers.render(approx.h, [&](int from, int to) {
            if (w == 4 * approx.w && h == 4 * approx.h) {
                // At these sample centres the two linear three-tap passes
                // reduce to weights 1,2,2,1 in each direction.
                auto vertical = [](const Beam& b) { return b.outer + b.inner * 2; };
                for (int y = from; y < to; ++y) {
                    auto* stripe = &beams[size_t(y) * w];
                    for (int x = 0; x < approx.w; ++x) {
                        auto* b = stripe + 4 * x;
                        approx.row(y)[x] =
                            (vertical(b[0]) + vertical(b[3]) + (vertical(b[1]) + vertical(b[2])) * 2) * (1 / 18.f);
                    }
                }
                return;
            }
            for (int y = from; y < to; ++y)
                for (int x = 0; x < approx.w; ++x) {
                    RGB total{};
                    for (int dy = -1; dy <= 1; ++dy) {
                        auto yy = sample((y + 0.5f) * h / approx.h - 0.5f + dy, h);
                        for (int dx = -1; dx <= 1; ++dx) {
                            auto xx = sample((x + 0.5f) * w / approx.w - 0.5f + dx, w);
                            total = total + mix(mix(beam(xx.a, yy.a), beam(xx.b, yy.a), xx.fraction),
                                                mix(beam(xx.a, yy.b), beam(xx.b, yy.b), xx.fraction), yy.fraction);
                        }
                    }
                    approx.row(y)[x] = total * (1 / 9.f);
                }
        });
        workers.render(approx.h, [&](int from, int to) {
            for (int y = from; y < to; ++y) {
                auto* row = intermediate.row(y);
                for (int x = 0; x < approx.w; ++x)
                    row[x] = approx.row(y)[x] * scatter.weights[0];
                for (int k = 1; k < int(scatter.weights.size()); ++k) {
                    auto* a = approx.row(clip(y - k, approx.h));
                    auto* b = approx.row(clip(y + k, approx.h));
                    for (int x = 0; x < approx.w; ++x)
                        row[x] = row[x] + (a[x] + b[x]) * scatter.weights[k];
                }
                scatter.horizontal(row, diffuse.row(y), approx.w);
            }
        });
    }
    void bloom_stripe(int stripe) {
        const int stripes = int(bloom_rows.size());
        int from = h * stripe / stripes, to = h * (stripe + 1) / stripes;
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
            int y = clip(row, h), at = slot(row);
            auto sy = sample((y + 0.5f) * approx.h / h - 0.5f, approx.h);
            approx.interpolate_row(sy, low_row.data());
            for (int x = 0; x < w; ++x) {
                RGB i = beam(x, y) * (columns[x].mask * amplify);
                RGB area = low_sample(x) * quake::levels_contrast;
                raw[x] = {bright(i.r, area.r), bright(i.g, area.g), bright(i.b, area.b)};
                residual[size_t(at) * w + x] = i - raw[x];
            }
            bloom.horizontal(raw.data(), blurred.data() + size_t(at) * w, w);
            int out = row - radius;
            if (out < from)
                continue;
            auto* base = blurred.data() + size_t(slot(out)) * w;
            for (int x = 0; x < w; ++x)
                sum[x] = base[x] * bloom.weights[0];
            for (int k = 1; k <= radius; ++k) {
                auto* a = blurred.data() + size_t(slot(out - k)) * w;
                auto* b = blurred.data() + size_t(slot(out + k)) * w;
                for (int x = 0; x < w; ++x)
                    sum[x] = sum[x] + (a[x] + b[x]) * bloom.weights[k];
            }
            float v = (out + 0.5f) / h;
            float edge_y =
                std::max(0., 1 - std::min(v, 1 - v) * (h / std::hypot(float(w), float(h))) / quake::border_size);
            sy = sample(v * approx.h - 0.5f, approx.h);
            diffuse.interpolate_row(sy, low_row.data());
            for (int x = 0; x < w; ++x) {
                RGB c = mix(residual[size_t(slot(out)) * w + x] + sum[x], low_sample(x) * quake::levels_contrast,
                            quake::diffusion_weight);
                if (columns[x].border > 0 || edge_y > 0) {
                    float border = std::max(0.f, 1 - std::hypot(columns[x].border, edge_y));
                    c = c * std::min(1.f, float(quake::border_compress) * border * border);
                }
                raster.row(out)[x] = {unit(c.r), unit(c.g), unit(c.b)};
            }
        }
    }
    void royale(const uint32_t* src) {
        prepare_royale(src);
        workers.render(int(bloom_rows.size()), [&](int first, int last) {
            for (int stripe = first; stripe < last; ++stripe)
                bloom_stripe(stripe);
        });
    }

    void present(uint32_t* dst, int width, int height, int pitch) {
        if (width != output_w || height != output_h) {
            if (width != w) {
                horizontal.setup(w, width);
                resized_rows.size(width, h);
            }
            vertical.setup(h, height);
            output_w = width;
            output_h = height;
        }
        if (width != w) {
            workers.render(h, [&](int from, int to) {
                for (int y = from; y < to; ++y) {
                    auto* in = raster.row(y);
                    auto* out = resized_rows.row(y);
                    for (int x = 0; x < width; ++x) {
                        auto span = horizontal.spans[x];
                        RGB sum{};
                        for (int k = 0; k < span.count; ++k)
                            sum = sum + in[span.first + k] * horizontal.weights[span.offset + k];
                        out[x] = sum;
                    }
                }
            });
        }
        // Integrate in linear light so subpixel masks retain their brightness
        // at fractional scales and on the double-density title screen.
        const Image& rows = width == w ? raster : resized_rows;
        workers.render(height, [&](int from, int to) {
            for (int y = from; y < to; ++y) {
                auto span = vertical.spans[y];
                auto* in = rows.row(span.first);
                for (int x = 0; x < width; ++x) {
                    RGB sum = in[x] * vertical.weights[span.offset];
                    for (int k = 1; k < span.count; ++k)
                        sum = sum + in[size_t(k) * width + x] * vertical.weights[span.offset + k];
                    dst[size_t(y) * pitch + x] = pack(sum, encoder);
                }
            }
        });
    }
};

Filter::Filter() : state(std::make_unique<State>()) {}
Filter::~Filter() = default;
void Filter::render(Mode mode, const uint32_t* src, int sw, int sh, uint32_t* dst, int w, int h, int pitch,
                    bool integer_picture) {
    bool flat = integer_picture && mode == Mode::Lottes;
    int sx = flat ? (w - 1) / sw + 1 : 0, sy = flat ? (h - 1) / sh + 1 : 0;
    if (state->mode != mode || state->sw != sw || state->sh != sh || state->integer_x != sx || state->integer_y != sy)
        state->setup(mode, sw, sh, sx, sy);
    if (mode == Mode::Lottes) {
        state->read_lottes_source(src);
        if (flat) {
            bool exact = state->w == w && state->h == h;
            state->lottes_integer(exact ? dst : nullptr, pitch);
            if (exact)
                return;
        } else {
            state->lottes_tv(w);
        }
    } else {
        state->royale(src);
    }
    state->present(dst, w, h, pitch);
}
} // namespace crt
