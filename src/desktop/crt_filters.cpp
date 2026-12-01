#include "crt_filter_state.h"

namespace crt {
Filter::Filter() : state(std::make_unique<State>()) {}
Filter::~Filter() = default;
void Filter::render(Mode mode, const uint32_t* source, int source_width, int source_height,
                    uint32_t* output, int width, int height, int pitch, bool integer_picture,
                    int screen_x, int screen_y) {
    auto& s = *state;
    if (s.mode != mode || s.source_width != source_width || s.source_height != source_height ||
        s.raster_width != width || s.raster_height != height || s.flat != integer_picture ||
        s.screen_x != screen_x || s.screen_y != screen_y) {
        s.mode = mode;
        s.source_width = source_width;
        s.source_height = source_height;
        s.raster_width = width;
        s.raster_height = height;
        s.flat = integer_picture;
        s.screen_x = screen_x;
        s.screen_y = screen_y;
        for (int i = 0; i <= levels; ++i) {
            float c = float(i) / levels;
            s.encoder[i] = uint8_t(std::lround(255 * (mode == Mode::Lottes ? srgb(c) : rec709(c))));
        }
        if (mode == Mode::Lottes)
            s.setup_lottes();
        else
            s.setup_royale();
    }
    if (mode == Mode::Lottes) {
        s.read_lottes_source(source);
        s.lottes(output, pitch);
    } else {
        s.royale(source, output, pitch);
    }
}
} // namespace crt
