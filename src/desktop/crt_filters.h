#pragma once
#include <cstdint>
#include <memory>

namespace crt {
enum class Mode { Lottes, Royale, LottesLite, Pvm };

class Filter {
  public:
    Filter();
    ~Filter();
    // Input and output are XRGB8888. Pitch and the picture origin are in physical output pixels.
    void render(Mode mode, const uint32_t* source, int source_width, int source_height, uint32_t* output,
                int output_width, int output_height, int pitch, bool integer_picture = false,
                int screen_x = 0, int screen_y = 0);

  private:
    struct State;
    std::unique_ptr<State> state;
};
} // namespace crt
