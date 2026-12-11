// Compare the production Royale and PVM shaders with the production CPU filter at actual
// working sizes. Supply a local 352 x 224 (or 448) native frame, B G R X bytes.
// The source game picture is not a test dependency and must not be committed.
#include "crt_filters.h"
#include "crt_lottes_gl.h"
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <vector>

int main(int argc, char** argv) {
    if (argc != 2) { std::fprintf(stderr, "Usage: crt-royale-gameplay frame.bgrx\n"); return 2; }
    constexpr int sw = 352;
    std::ifstream input(argv[1], std::ios::binary | std::ios::ate);
    const auto bytes = input.tellg();
    if (bytes != sw * 224 * 4 && bytes != sw * 448 * 4) return 2;
    const int sh = int(bytes) / (4 * sw);
    std::vector<Uint32> src(size_t(sw) * sh);
    input.seekg(0);
    for (auto& pixel : src) {
        std::array<unsigned char, 4> b;
        if (!input.read(reinterpret_cast<char*>(b.data()), 4)) return 2;
        pixel = (Uint32(b[2]) << 16) | (Uint32(b[1]) << 8) | b[0];
    }
    if (!SDL_Init(SDL_INIT_VIDEO)) return 1;
    auto* window = SDL_CreateWindow("Royale pixel check", 64, 64, SDL_WINDOW_HIDDEN);
    auto* renderer = window ? SDL_CreateRenderer(window, "opengl") : nullptr;
    if (!renderer) { std::fprintf(stderr, "%s\n", SDL_GetError()); return 1; }
    bool pass = true;
    crt::OpenGlCrt gpu;
    crt::Filter cpu;
    for (auto mode : {crt::Mode::Royale, crt::Mode::Pvm}) for (int output_width : {1920, 3840}) {
        const int height = output_width * 9 / 16, width = height * 4 / 3, left = (output_width - width) / 2;
        auto* target = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_TARGET, width, height);
        if (!target || !SDL_SetRenderTarget(renderer, target) ||
            !gpu.draw(renderer, src.data(), sw, sh, width, height, left, {0,0,float(width),float(height)}, true, mode, 0)) {
            std::fprintf(stderr, "GPU render failed: %s\n", SDL_GetError()); return 1;
        }
        SDL_Surface* raw = SDL_RenderReadPixels(renderer, nullptr);
        auto* pixels = raw ? SDL_ConvertSurface(raw, SDL_PIXELFORMAT_XRGB8888) : nullptr;
        SDL_DestroySurface(raw);
        if (!pixels || pixels->w != width || pixels->h != height) return 1;
        std::vector<Uint32> reference(size_t(width) * height);
        cpu.render(mode, src.data(), sw, sh, reference.data(), width, height, width, false, left, 0);
        size_t changed = 0, beyond = 0;
        int worst = 0;
        for (int y = 0; y < height; ++y) {
            const auto* row = reinterpret_cast<const Uint32*>(static_cast<const Uint8*>(pixels->pixels) + y * pixels->pitch);
            for (int x = 0; x < width; ++x) {
                int maximum = 0;
                for (int shift : {0,8,16})
                    maximum = std::max(maximum, std::abs(int((row[x] >> shift) & 255) -
                        int((reference[size_t(y) * width + x] >> shift) & 255)));
                changed += maximum != 0;
                beyond += maximum > 4;
                worst = std::max(worst, maximum);
            }
        }
        std::printf("%s %dx%d: %zu/%zu pixels differ, max channel delta %d, %zu beyond 4\n",
                    mode == crt::Mode::Pvm ? "PVM" : "Royale", width, height, changed, reference.size(), worst, beyond);
        pass &= beyond == 0;
        SDL_DestroySurface(pixels);
        SDL_SetRenderTarget(renderer, nullptr);
        SDL_DestroyTexture(target);
    }
    gpu.close(); SDL_DestroyRenderer(renderer); SDL_DestroyWindow(window); SDL_Quit();
    return pass ? 0 : 1;
}
