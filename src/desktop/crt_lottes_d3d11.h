#pragma once
#ifdef _WIN32
#include <cstdint>
#include <memory>
#include "crt_filters.h"
struct ID3D11Device;
struct ID3D11Texture2D;

namespace crt {
class LottesD3D11 {
  public:
    explicit LottesD3D11(ID3D11Device* device, Mode mode = Mode::Lottes);
    ~LottesD3D11();
    LottesD3D11(const LottesD3D11&) = delete;
    LottesD3D11& operator=(const LottesD3D11&) = delete;

    // Submit on the renderer thread, after flushing its previous SDL work.
    // Source is tightly packed XRGB8888. Output is borrowed RGBA8_UNORM and
    // retains its identity unless output dimensions change or the object dies.
    ID3D11Texture2D* render(const uint32_t* source, int source_width, int source_height,
                            int width, int height, int screen_x = 0, int screen_y = 0);
  private:
    struct State;
    std::unique_ptr<State> state;
};
}
#endif
