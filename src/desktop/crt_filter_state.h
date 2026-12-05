#pragma once

#include "crt_filters.h"
#include "crt_sampling.h"
#include "../scanlines.h"

namespace crt {
struct LottesAxis {
    int step = 1, count = 1;
    std::vector<std::array<int, 2>> taps;
};
struct RoyaleColumn {
    int left, mid, right;
    float mask, border;
    Sample low;
};
struct RoyaleSpan {
    int end, left, mid, right;
};
struct BloomRows {
    std::vector<RGB> raw, blurred, residual, sum, low_row;
};
// Signed distance from a source-line centre, quantized once for both filters.
constexpr int beam_phases = 128;
struct BeamTap {
    int line, phase;
};

struct Filter::State {
    ScanlineWorkers workers{12};
    int source_width = 0, source_height = 0, raster_width = 0, raster_height = 0;
    Mode mode = Mode::Lottes;
    Encoder encoder{};
    int screen_x = 0, screen_y = 0;
    std::vector<BeamTap> beam_taps;
    int taps_per_pixel = 1;
    LottesAxis lottes_x;
    std::array<float, 2 * 255 + 1> lottes_linear{};
    Image lottes_grid, lottes_horz3, lottes_horz5;
    std::array<std::array<float, 3 * 255 + 1>, beam_phases / 2 + 1> beam_lut{};
    std::vector<RoyaleColumn> columns;
    std::vector<RoyaleSpan> royale_spans;
    std::vector<float> royale_border_factors;
    std::vector<int> royale_border_rows;
    Image beams;
    std::vector<std::array<uint16_t, 3>> royale_preblur;
    Image bloom_approximation, diffuse, intermediate;
    Kernel bloom, scatter{1.7533203125f, 4};
    std::vector<BloomRows> bloom_rows;
    float center = 0;

    void setup_beam_rows();
    void setup_lottes();
    void setup_royale();
    void lottes(const uint32_t* source, uint32_t* output, int pitch);
    void prepare_royale(const uint32_t* source);
    void bloom_stripe(int stripe, uint32_t* output, int pitch);
    void royale(const uint32_t* source, uint32_t* output, int pitch);
};
} // namespace crt
