#include "crt_filter_state.h"

namespace crt {
void Filter::State::setup_lottes_lite() {
    lite_columns.resize(raster_width);
    lite_mask.resize(raster_width);
    for (int x = 0; x < raster_width; ++x) {
        lite_columns[x] = lite::column(x, raster_width, source_width);
        lite_mask[x] = lite::grille(lite::stripe(x + screen_x));
    }
    lite_rows.resize(raster_height);
    for (int y = 0; y < raster_height; ++y)
        lite_rows[y] = lite::row(y, raster_height, source_height);
    lite_linear.resize(source_width, source_height);
    lite_horizontal.resize(raster_width, source_height);
    for (int i = 0; i < 256; ++i) lottes_linear[i] = lite::linearize(i);
}

void Filter::State::lottes_lite(const uint32_t* source, uint32_t* output, int pitch) {
    workers.render(source_height, [&](int from, int to) {
        for (int y = from; y < to; ++y) {
            auto* row = lite_linear.row(y);
            const auto* input = source + size_t(y) * source_width;
            for (int x = 0; x < source_width; ++x) {
                const auto p = input[x];
                row[x] = {lottes_linear[(p >> 16) & 255], lottes_linear[(p >> 8) & 255], lottes_linear[p & 255]};
            }
            auto* result = lite_horizontal.row(y);
            for (int x = 0; x < raster_width; ++x) {
                const auto [a, b, f] = lite_columns[x];
                result[x] = mix(row[a], row[b], f);
            }
        }
    });
    workers.render(raster_height, [&](int from, int to) {
        for (int y = from; y < to; ++y) {
            const auto [a, b, wa, wb] = lite_rows[y];
            const auto* first = lite_horizontal.row(a);
            const auto* second = lite_horizontal.row(b);
            auto* result = output + size_t(y) * pitch;
            for (int x = 0; x < raster_width; ++x)
                result[x] = pack(lite::tone((first[x] * wa + second[x] * wb) * lite_mask[x]), encoder);
        }
    });
}
} // namespace crt
