// EasyMode CRT Aperture (GPL), fixed PVM preset. See licenses/CRT-filters.txt.
#include "crt_filter_state.h"
#include <numbers>

namespace crt {
namespace {
PvmAxis axis(double pos, int size) {
    int cell = int(std::floor(pos));
    float d = float(pos - cell - .5);
    auto weight = [](float t) { return std::exp2(-4.f * t * t); };
    RGB w{weight(d + 1), weight(d), weight(d - 1)};
    return {clip(cell - 1, size), clip(cell, size), clip(cell + 1, size),
            w * (1.f / (w.r + w.g + w.b)), d};
}

float neighbour(float distance, int sharpness) {
    double t = std::max(0., .5 - (.5 - std::abs(distance)) * sharpness);
    auto tap = [](double x) {
        if (x == 0.) return .5;
        x *= std::numbers::pi;
        return std::sin(x) * std::sin(x * .5) / (x * x);
    };
    double a = tap(t + 1) + tap(t), b = tap(t - 1) + tap(t - 2);
    return float(b / (a + b));
}
}

void Filter::State::setup_pvm() {
    for (int i = 0; i < 256; ++i) pvm_linear[i] = std::pow(i / 255.f, 2.4f);
    // Index the gamma table by sqrt(linear) for extra precision near black.
    for (int i = 0; i <= levels; ++i)
        encoder[i] = uint8_t(std::lround(255 * std::pow(float(i) / levels, 2.f / 2.4f)));
    pvm_columns.resize(raster_width);
    pvm_rows.resize(raster_height);
    pvm_horizontal.resize(size_t(raster_width) * source_height);
    for (int x = 0; x < raster_width; ++x) {
        auto a = axis((x + .5) * source_width / raster_width, source_width);
        pvm_columns[x] = {a, neighbour(a.distance, 1), neighbour(a.distance, 3)};
    }
    const int scale = std::max(1, raster_height / source_height);
    const double offset = scale % 2 == 0 ? .5 / scale : 0.;
    for (int y = 0; y < raster_height; ++y) {
        double pos = (y + .5) * source_height / raster_height - offset;
        pvm_rows[y] = axis(std::max(pos, std::floor(pos + .00003)), source_height);
    }
}

void Filter::State::pvm(const uint32_t* source, uint32_t* output, int pitch) {
    // Reuse both horizontal reconstructions and the horizontal glow across
    // all output rows of the same source line.
    workers.render(source_height, [&](int first, int last) {
        for (int y = first; y < last; ++y) {
            const auto* row = source + size_t(y) * source_width;
            auto* dest = pvm_horizontal.data() + size_t(y) * raster_width;
            auto pixel = [&](int i) {
                auto p = row[i];
                return RGB{pvm_linear[(p >> 16) & 255], pvm_linear[(p >> 8) & 255], pvm_linear[p & 255]};
            };
            for (int x = 0; x < raster_width; ++x) {
                const auto& [a, soft, sharp] = pvm_columns[x];
                RGB l = pixel(a.lo), m = pixel(a.mid), r = pixel(a.hi);
                RGB other = a.distance < 0 ? l : r;
                RGB c = mix(m, other, soft);
                RGB product = c * mix(m, other, sharp);
                auto inverse = [](float v) { return 1.f / (.5f + std::pow(v, .4f)); };
                dest[x] = {{std::sqrt(product.r), std::sqrt(product.g), std::sqrt(product.b)},
                           {inverse(c.r), inverse(c.g), inverse(c.b)},
                           l * a.w.r + m * a.w.g + r * a.w.b};
            }
        }
    });
    workers.render(raster_height, [&](int first, int last) {
        for (int y = first; y < last; ++y) {
            const auto& a = pvm_rows[y];
            const auto* top = pvm_horizontal.data() + size_t(a.lo) * raster_width;
            const auto* row = pvm_horizontal.data() + size_t(a.mid) * raster_width;
            const auto* bottom = pvm_horizontal.data() + size_t(a.hi) * raster_width;
            const float d = std::abs(a.distance * 2);
            auto* dest = output + size_t(y) * pitch;
            for (int x = 0; x < raster_width; ++x) {
                auto [c, beam, glow] = row[x];
                glow = top[x].glow * a.w.r + glow * a.w.g + bottom[x].glow * a.w.b;
                int stripe = (x + screen_x) % 3;
                auto channel = [&](float v, float inv, float g, int index) {
                    float t = unit(1 - d * inv);
                    v *= t * t * (3 - 2 * t) * inv;
                    g = unit(g - v);
                    v = (v + .055f * g * g) * (stripe == index ? 1.2f : .9f) + .025f * g;
                    return std::sqrt(1.5f * v);
                };
                dest[x] = pack({channel(c.r, beam.r, glow.r, 0), channel(c.g, beam.g, glow.g, 1),
                                channel(c.b, beam.b, glow.b, 2)}, encoder);
            }
        }
    });
}
} // namespace crt
