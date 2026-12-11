#include "crt_filter_state.h"

namespace crt {
void Filter::State::setup_beam_rows() {
    double lines_per_pixel = double(source_height) / raster_height;
    // Integrate the beam footprint when there are too few output rows to
    // resolve its shape. At exactly 2x, centre the beam on a drawable row.
    taps_per_pixel = raster_height < 3 * source_height ? 8 * int(std::ceil(lines_per_pixel)) : 1;
    double offset = raster_height == 2 * source_height ? -0.25 : 0;
    beam_taps.resize(size_t(raster_height) * taps_per_pixel);
    for (int y = 0; y < raster_height; ++y) {
        for (int k = 0; k < taps_per_pixel; ++k) {
            double position = (y + (k + 0.5) / taps_per_pixel) * lines_per_pixel + offset;
            int line = int(std::floor(position));
            int phase = int(std::lround((position - line) * beam_phases));
            beam_taps[size_t(y) * taps_per_pixel + k] = {clip(line, source_height), phase};
        }
    }
}

Filter::Filter() : state(std::make_unique<State>()) {}
Filter::~Filter() = default;
void Filter::render(Mode mode, const uint32_t* source, int source_width, int source_height,
                    uint32_t* output, int width, int height, int pitch, bool /*integer_picture*/,
                    int screen_x, int screen_y) {
    auto& s = *state;
    if (s.mode != mode || s.source_width != source_width || s.source_height != source_height ||
        s.raster_width != width || s.raster_height != height ||
        s.screen_x != screen_x || s.screen_y != screen_y) {
        s.mode = mode;
        s.source_width = source_width;
        s.source_height = source_height;
        s.raster_width = width;
        s.raster_height = height;
        s.screen_x = screen_x;
        s.screen_y = screen_y;
        for (int i = 0; i <= levels; ++i) {
            float c = float(i) / levels;
            s.encoder[i] = uint8_t(std::lround(255 * (mode == Mode::Royale ? rec709(c) : srgb(c))));
        }
        if (mode == Mode::LottesLite) {
            s.setup_lottes_lite();
        } else if (mode == Mode::Pvm) {
            s.setup_pvm();
        } else {
            s.setup_beam_rows();
            if (mode == Mode::Lottes)
                s.setup_lottes();
            else
                s.setup_royale();
        }
    }
    if (mode == Mode::Lottes) {
        s.lottes(source, output, pitch);
    } else if (mode == Mode::LottesLite) {
        s.lottes_lite(source, output, pitch);
    } else if (mode == Mode::Pvm) {
        s.pvm(source, output, pitch);
    } else {
        s.royale(source, output, pitch);
    }
}
} // namespace crt
