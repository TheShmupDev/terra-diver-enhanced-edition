// Opt-in native Windows integration check. Requires the interactive Direct3D
// desktop; the independent backend tests can run without a window/swap chain.
#include <SDL3/SDL.h>
#include <d3d11.h>
#include "crt_filters.h"
#include "crt_gpu_present.h"
#if defined(TERRA_HAVE_LOTTES_D3D11)
#include "crt_lottes_d3d11.h"
#endif
#if defined(TERRA_HAVE_ROYALE_D3D11)
#include "crt_royale_d3d11.h"
#endif
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <vector>

static bool compare(SDL_Surface* readback, const std::vector<uint32_t>& reference,
                    int w, int h, int tolerance) {
    if (!readback) return false;
    auto* converted = SDL_ConvertSurface(readback, SDL_PIXELFORMAT_RGBA32);
    SDL_DestroySurface(readback);
    if (!converted) return false;
    int maximum = 0;
    unsigned differing = 0;
    if (converted->w != w || converted->h != h) {
        SDL_DestroySurface(converted);
        return false;
    }
    const auto* pixels = static_cast<const unsigned char*>(converted->pixels);
    for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) {
        const uint32_t q = reference[size_t(y) * w + x];
        const auto* p = pixels + size_t(y) * converted->pitch + x * 4;
        const int error = std::max({std::abs(int(p[0]) - int((q >> 16) & 255)),
                                    std::abs(int(p[1]) - int((q >> 8) & 255)),
                                    std::abs(int(p[2]) - int(q & 255))});
        maximum = std::max(maximum, error);
        differing += error != 0;
    }
    SDL_DestroySurface(converted);
    std::printf("SDL readback: %d x %d, max channel delta %d, %u differing pixels\n",
                w, h, maximum, differing);
    return maximum <= tolerance;
}

template<typename BackEnd>
static bool run_mode(SDL_Renderer* renderer, ID3D11Device* device, crt::Mode mode, int w, int h) {
    constexpr int sw = 352, sh = 224;
    std::vector<uint32_t> source(sw * sh), reference(size_t(w) * h);
    crt::Filter cpu;
    crt::GpuPresentation bridge;
    BackEnd gpu(device);
    bool ok = true;
    SDL_FRect rect{0,0,float(w),float(h)};
    // Do not read back the first frame: it leaves the wrapped PS texture bound,
    // exercising the dependency when the compute pass rewrites it next frame.
    for (unsigned n = 0; n < 3 && ok; ++n) {
        for (int y = 0; y < sh; ++y) for (int x = 0; x < sw; ++x) {
            const auto r = (x * 13 + y + 19 * n) & 255;
            const auto g = (x + y * 9 + 21 * n) & 255;
            const auto b = (x * 3 + y * 7 + 11 * n) & 255;
            source[y * sw + x] = uint32_t((r << 16) | (g << 8) | b);
        }
        SDL_SetRenderDrawColor(renderer, 0, 0, 0, SDL_ALPHA_OPAQUE);
        ok = SDL_RenderClear(renderer) && bridge.begin_compute(renderer);
        if (!ok) break;
        auto* image = gpu.render(source.data(), sw, sh, w, h, 0, 0);
        ok = image && bridge.draw(renderer, image, w, h, rect);
        if (ok && n) {
            cpu.render(mode, source.data(), sw, sh, reference.data(), w, h, w);
            // The full-resolution FP32 Royale path was qualified to a one
            // 8-bit code delta per channel. Lottes must remain bit exact.
            const int tolerance = mode == crt::Mode::Royale ? 1 : 0;
            ok = compare(SDL_RenderReadPixels(renderer, nullptr), reference, w, h, tolerance);
        }
        ok = SDL_RenderPresent(renderer) && ok;
    }
    bridge.reset();
    return ok;
}

int main(int argc, char** argv) {
    const int width = argc == 3 ? std::atoi(argv[1]) : 640;
    const int height = argc == 3 ? std::atoi(argv[2]) : 480;
    if (width < 1 || height < 1 || width > 4096 || height > 3072) return 2;
    if (!SDL_Init(SDL_INIT_VIDEO)) return 2;
    SDL_SetHint(SDL_HINT_WINDOW_ACTIVATE_WHEN_SHOWN, "0");
    SDL_SetHint(SDL_HINT_WINDOW_ACTIVATE_WHEN_RAISED, "0");
    SDL_Window* window = SDL_CreateWindow("Terra Diver isolated CRT GPU test", width, height, 0);
    SDL_Renderer* renderer = window ? SDL_CreateRenderer(window, "direct3d11") : nullptr;
    auto* device = static_cast<ID3D11Device*>(crt::GpuPresentation::d3d11_device(renderer));
    int w = 0, h = 0;
    bool ok = device && SDL_GetRenderOutputSize(renderer, &w, &h);
    if (ok) {
        SDL_SetRenderVSync(renderer, 0);
#if defined(TERRA_HAVE_LOTTES_D3D11)
        ok = run_mode<crt::LottesD3D11>(renderer, device, crt::Mode::Lottes, w, h);
#endif
#if defined(TERRA_HAVE_ROYALE_D3D11)
        if (ok) ok = run_mode<crt::D3D11Royale>(renderer, device, crt::Mode::Royale, w, h);
#endif
    }
    if (!ok) std::fprintf(stderr, "SDL D3D11 CRT integration test failed: %s\n", SDL_GetError());
    if (renderer) SDL_DestroyRenderer(renderer);
    if (window) SDL_DestroyWindow(window);
    SDL_Quit();
    return ok ? 0 : 1;
}
