// Full-quality Direct3D 11 CRT interop for the desktop host.
#include "crt_gpu_present.h"
#include "crt_modes.h"
#include <d3d11.h>
#if defined(TERRA_HAVE_LOTTES_D3D11)
#include "crt_lottes_d3d11.h"
#endif
#if defined(TERRA_HAVE_ROYALE_D3D11)
#include "crt_royale_d3d11.h"
#endif

struct CrtGpuPreview {
    crt::GpuPresentation presentation;
    ID3D11Device* device = nullptr;
    ID3D11Texture2D* output = nullptr;
    int effect = 0, width = 0, height = 0, x = 0, y = 0, sw = 0, sh = 0;
    bool unavailable = false;
#if defined(TERRA_HAVE_LOTTES_D3D11)
    std::unique_ptr<crt::LottesD3D11> lottes, lottes_lite, pvm;
#endif
#if defined(TERRA_HAVE_ROYALE_D3D11)
    std::unique_ptr<crt::D3D11Royale> royale;
#endif

    void clear() {
        presentation.reset();
#if defined(TERRA_HAVE_LOTTES_D3D11)
        lottes.reset();
        lottes_lite.reset();
        pvm.reset();
#endif
#if defined(TERRA_HAVE_ROYALE_D3D11)
        royale.reset();
#endif
        device = nullptr;
        output = nullptr;
        unavailable = false;
        effect = 0;
    }

    bool draw(SDL_Renderer* renderer, int requested, const uint32_t* source, int source_w, int source_h,
              const terra_output::Rect& work, const SDL_FRect& dest, bool dirty) {
        const char* gpu_override = SDL_getenv("TERRA_CRT_GPU");
        if (gpu_override && std::strcmp(gpu_override, "0") == 0) return false;
        auto* current = static_cast<ID3D11Device*>(crt::GpuPresentation::d3d11_device(renderer));
        if (!current) return false;
        if (device != current) { clear(); device = current; }
        const int w = work.w, h = work.h, px = work.x, py = work.y;
        const bool changed = requested != effect || w != width || h != height ||
                             px != x || py != y || source_w != sw || source_h != sh;
        if (changed) {
            output = nullptr;
            unavailable = false;
            effect = requested; width = w; height = h; x = px; y = py; sw = source_w; sh = source_h;
        }
        if (unavailable) return false;
        if (dirty || !output) {
            if (!presentation.begin_compute(renderer)) { unavailable = true; return false; }
            try {
#if defined(TERRA_HAVE_LOTTES_D3D11)
                if (effect == terra_crt::Pvm) {
                    if (!pvm) pvm = std::make_unique<crt::LottesD3D11>(device, crt::Mode::Pvm);
                    output = pvm->render(source, sw, sh, w, h, x, y);
                } else if (effect == terra_crt::LottesLite) {
                    if (!lottes_lite) lottes_lite = std::make_unique<crt::LottesD3D11>(device, crt::Mode::LottesLite);
                    output = lottes_lite->render(source, sw, sh, w, h, x, y);
                } else if (effect == terra_crt::Lottes) {
                    if (!lottes) lottes = std::make_unique<crt::LottesD3D11>(device);
                    output = lottes->render(source, sw, sh, w, h, x, y);
                }
#endif
#if defined(TERRA_HAVE_ROYALE_D3D11)
                if (effect == terra_crt::Royale) {
                    if (!royale) royale = std::make_unique<crt::D3D11Royale>(device);
                    output = royale->render(source, sw, sh, w, h, x, y);
                }
#endif
            } catch (const std::bad_alloc&) {
                output = nullptr;
            }
        }
        if (output && presentation.draw(renderer, output, w, h, dest)) return true;
        // Fall through to the reference implementation at the identical size.
        // No other effect, filtering mode or lower-quality target is substituted.
        unavailable = true;
        output = nullptr;
        presentation.reset();
        return false;
    }
};

static CrtGpuPreview crt_gpu_preview;
static bool crt_was_drawing_gpu;
