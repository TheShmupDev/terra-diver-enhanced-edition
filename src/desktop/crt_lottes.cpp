// Timothy Lottes' public-domain CRTLottes.fx, specialized to the saved
// Quake ReShade settings. See licenses/CRT-filters.txt.
#include "crt_filter_state.h"

namespace crt {
namespace {
// At 2560x1440 the preset's 640x360 sampling grid has four physical pixels
// per horizontal cell. Vertical reconstruction follows the game scanlines.
constexpr int cell = 4;
constexpr RGB grille[] = {{1.5f, .5f, .5f}, {.5f, 1.5f, .5f}, {.5f, .5f, 1.5f}};

struct Weights {
    std::array<float, 3> horz3;
    std::array<float, 5> horz5;
};

const auto weights = [] {
    std::array<Weights, cell> result;
    for (int phase = 0; phase < cell; ++phase) {
        float dist = .5f - (phase + .5f) / cell;
        auto gaussian = [&](int offset, float hardness) {
            float d = dist + offset;
            return std::exp2(hardness * d * d);
        };
        auto horizontal = [&](auto& kernel) {
            float sum = 0;
            for (int i = 0; i < int(kernel.size()); ++i)
                sum += kernel[i] = gaussian(i - int(kernel.size()) / 2, -3.f);
            for (auto& k : kernel)
                k /= sum;
        };
        horizontal(result[phase].horz3);
        horizontal(result[phase].horz5);
    }
    return result;
}();

const auto scan_weights = [] {
    std::array<std::array<float, 3>, beam_phases + 1> table;
    for (int phase = 0; phase <= beam_phases; ++phase) {
        for (int i = 0; i < 3; ++i) {
            float d = .5f - float(phase) / beam_phases + i - 1;
            table[phase][i] = std::exp2(-8.f * d * d);
        }
    }
    return table;
}();

// Fetch reads the two backbuffer pixels straddling a Quake cell centre.
// When the source is too dense for that grid, sample each output pixel in
// this axis to keep narrow details. The grille always uses screen phase.
LottesAxis source_axis(int size, int origin, int source) {
    LottesAxis axis;
    axis.step = size < cell * source ? 1 : cell;
    axis.count = axis.step == cell ? 2 : 1;
    int phase = origin % axis.step;
    axis.taps.resize((size + phase + axis.step - 1) / axis.step);
    for (int group = 0; group < int(axis.taps.size()); ++group) {
        int first = group * axis.step - phase + (axis.step - axis.count) / 2;
        for (int k = 0; k < axis.count; ++k) {
            int pos = first + k;
            axis.taps[group][k] = pos < 0 || pos >= size ? -1 : int((pos + .5) * source / size);
        }
    }
    return axis;
}

template<size_t N>
RGB horizontal(const RGB* center, const std::array<float, N>& k) {
    RGB c{};
    for (int i = 0; i < int(N); ++i)
        c = c + center[i - int(N) / 2] * k[i];
    return c;
}
} // namespace

void Filter::State::setup_lottes() {
    lottes_x = source_axis(raster_width, screen_x, source_width);
    // Pad Horz5 horizontally and the adjacent Horz3 lines vertically with black.
    lottes_grid.resize(int(lottes_x.taps.size()) + 4, source_height);
    std::fill(lottes_grid.pixels.begin(), lottes_grid.pixels.end(), RGB{});
    lottes_horz3.resize(raster_width, source_height + 2);
    lottes_horz5.resize(raster_width, source_height);
    std::fill(lottes_horz3.pixels.begin(), lottes_horz3.pixels.end(), RGB{});
    int total = lottes_x.count * 255;
    for (int i = 0; i <= total; ++i) {
        float c = float(i) / total;
        lottes_linear[i] = c <= .04045f ? c / 12.92f : std::pow((c + .055f) / 1.055f, 2.4f);
    }
}

void Filter::State::lottes(const uint32_t* source, uint32_t* output, int pitch) {
    workers.render(source_height, [&](int from, int to) {
        for (int y = from; y < to; ++y) {
            RGB* row = lottes_grid.row(y) + 2;
            for (int x = 0; x < int(lottes_x.taps.size()); ++x) {
                RGB sum{};
                for (int i = 0; i < lottes_x.count; ++i) {
                    int sx = lottes_x.taps[x][i];
                    if (sx >= 0)
                        sum = sum + unpack(source[size_t(y) * source_width + sx]);
                }
                row[x] = {lottes_linear[int(sum.r)], lottes_linear[int(sum.g)], lottes_linear[int(sum.b)]};
            }
            for (int x = 0; x < raster_width; ++x) {
                int gx = (x + screen_x % lottes_x.step) / lottes_x.step;
                const auto& k = weights[(x + screen_x) % cell];
                lottes_horz3.row(y + 1)[x] = horizontal(row + gx, k.horz3);
                lottes_horz5.row(y)[x] = horizontal(row + gx, k.horz5);
            }
        }
    });
    workers.render(raster_height, [&](int from, int to) {
        for (int y = from; y < to; ++y) {
            for (int x = 0; x < raster_width; ++x) {
                RGB c{};
                for (int i = 0; i < taps_per_pixel; ++i) {
                    auto [line, phase] = beam_taps[size_t(y) * taps_per_pixel + i];
                    const auto& v = scan_weights[phase];
                    c = c + lottes_horz3.row(line)[x] * v[0] + lottes_horz5.row(line)[x] * v[1] +
                        lottes_horz3.row(line + 2)[x] * v[2];
                }
                // The installed shader adds Tri to itself when bloom is off.
                RGB mask = grille[(x + screen_x) % 3] * (2.f / taps_per_pixel);
                output[size_t(y) * pitch + x] = pack(c * mask, encoder);
            }
        }
    });
}
} // namespace crt
