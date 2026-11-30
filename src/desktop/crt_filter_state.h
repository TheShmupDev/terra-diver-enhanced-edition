#pragma once

#include "crt_filters.h"
#include "crt_sampling.h"
#include "../scanlines.h"

namespace crt {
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

struct Filter::State {
    ScanlineWorkers workers{12};
    int source_width = 0, source_height = 0, raster_width = 0, raster_height = 0;
    Mode mode = Mode::Lottes;
    Encoder encoder{};
    std::array<float, 256> linear{};
    std::vector<LottesPixel> lottes_pixels;
    std::vector<LottesColumn> lottes_columns;
    std::vector<LottesRow> lottes_rows;
    int integer_scale_x = 0, integer_scale_y = 0;
    std::array<std::array<float, 4>, phases + 1> lottes_weights;
    std::array<std::array<float, 2>, phases + 1> scan;
    Image linear_source;
    Image raster, resized_rows;
    ResampleAxis horizontal, vertical;
    int output_width = 0, output_height = 0;
    std::array<std::array<float, 3 * 255 + 1>, 2> beam_lut{};
    std::vector<RoyaleColumn> columns;
    std::vector<Beam> beams;
    Image bloom_approximation, diffuse, intermediate;
    Kernel bloom, scatter{1.7533203125f, 4};
    std::vector<BloomRows> bloom_rows;
    float center = 0;

    void setup(Mode requested_mode, int source_dots, int source_lines, int scale_x, int scale_y);
    RGB lottes_sample(int texel, int horizontal_phase, const std::array<float, 2>& weights) const;
    RGB beam(int x, int y) const;
    void setup_lottes();
    void setup_royale();
    void read_lottes_source(const uint32_t* source);
    void lottes_integer(uint32_t* output, int pitch);
    void lottes_tv(int width);
    void prepare_royale(const uint32_t* source);
    void bloom_stripe(int stripe);
    void royale(const uint32_t* source);
    void present(uint32_t* output, int width, int height, int pitch);
};
} // namespace crt
