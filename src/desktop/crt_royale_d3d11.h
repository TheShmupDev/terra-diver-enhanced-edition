// Full-resolution CRT Royale backend on the desktop's existing D3D11 device.
#pragma once

#include <cstdint>
#include <memory>

struct ID3D11Device;
struct ID3D11Texture2D;

namespace crt {
class D3D11Royale {
public:
    explicit D3D11Royale(ID3D11Device* device);
    ~D3D11Royale();
    D3D11Royale(const D3D11Royale&) = delete;
    D3D11Royale& operator=(const D3D11Royale&) = delete;

    // Borrowed RGBA8_UNORM surface; remains valid until the next resize or
    // until destruction. No swapchain, synchronization wait or GPU readback.
    ID3D11Texture2D* render(const uint32_t* xrgb, int sw, int sh, int width, int height,
                            int screen_x, int screen_y) noexcept;
private:
    struct State;
    std::unique_ptr<State> state;
};
} // namespace crt
