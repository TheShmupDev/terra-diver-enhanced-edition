#include "crt_filter_state.h"

namespace crt {
void Filter::State::setup(Mode requested_mode, int source_dots, int source_lines, int scale_x,
                          int scale_y) {
    mode = requested_mode;
    source_width = source_dots;
    source_height = source_lines;
    integer_scale_x = scale_x;
    integer_scale_y = scale_y;
    raster_width = (scale_x ? scale_x : 3) * source_width;
    raster_height = (scale_y ? scale_y : 4) * source_height;
    if (!scale_x)
        raster.resize(raster_width, raster_height);
    output_width = output_height = 0;
    for (int i = 0; i <= levels; ++i) {
        float c = float(i) / levels;
        encoder[i] = uint8_t(std::lround(255 * (requested_mode == Mode::Lottes ? srgb(c) : rec709(c))));
    }
    if (mode == Mode::Lottes)
        setup_lottes();
    else
        setup_royale();
}

void Filter::State::present(uint32_t* output, int width, int height, int pitch) {
    if (width != output_width || height != output_height) {
        if (width != raster_width) {
            horizontal.setup(raster_width, width);
            resized_rows.resize(width, raster_height);
        }
        vertical.setup(raster_height, height);
        output_width = width;
        output_height = height;
    }
    if (width != raster_width) {
        workers.render(raster_height, [&](int from, int to) {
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
    const Image& rows = width == raster_width ? raster : resized_rows;
    workers.render(height, [&](int from, int to) {
        for (int y = from; y < to; ++y) {
            auto span = vertical.spans[y];
            auto* in = rows.row(span.first);
            for (int x = 0; x < width; ++x) {
                RGB sum = in[x] * vertical.weights[span.offset];
                for (int k = 1; k < span.count; ++k)
                    sum = sum + in[size_t(k) * width + x] * vertical.weights[span.offset + k];
                output[size_t(y) * pitch + x] = pack(sum, encoder);
            }
        }
    });
}

Filter::Filter() : state(std::make_unique<State>()) {}
Filter::~Filter() = default;
void Filter::render(Mode mode, const uint32_t* source, int source_width, int source_height,
                    uint32_t* output, int output_width, int output_height, int pitch,
                    bool integer_picture) {
    const bool integer_lottes = integer_picture && mode == Mode::Lottes;
    const int scale_x = integer_lottes ? (output_width - 1) / source_width + 1 : 0;
    const int scale_y = integer_lottes ? (output_height - 1) / source_height + 1 : 0;
    if (state->mode != mode || state->source_width != source_width ||
        state->source_height != source_height || state->integer_scale_x != scale_x ||
        state->integer_scale_y != scale_y)
        state->setup(mode, source_width, source_height, scale_x, scale_y);
    if (mode == Mode::Lottes) {
        state->read_lottes_source(source);
        if (integer_lottes) {
            bool exact = state->raster_width == output_width && state->raster_height == output_height;
            state->lottes_integer(exact ? output : nullptr, pitch);
            if (exact)
                return;
        } else {
            state->lottes_tv(output_width);
        }
    } else {
        state->royale(source);
    }
    state->present(output, output_width, output_height, pitch);
}
} // namespace crt
