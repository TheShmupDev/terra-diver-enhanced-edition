#pragma once
#include <cstdint>
#include <memory>

namespace crt {
enum class Mode { Lottes, Royale };

class Filter {
  public:
    Filter();
    ~Filter();
    // Input and output are XRGB8888. Pitch is in pixels.
    void render(Mode mode, const uint32_t* source, int sw, int sh, uint32_t* output, int w, int h, int pitch,
                bool integer_picture = false);

  private:
    struct State;
    std::unique_ptr<State> state;
};
} // namespace crt
