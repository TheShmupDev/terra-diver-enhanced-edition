#pragma once

// Direct3D11 and SDL share one device, one immediate context and one present.
// No swap chain of our own and no CPU readback on the gameplay path.
#include <SDL3/SDL.h>
#include <cstring>

namespace crt {
class GpuPresentation {
public:
    static void* d3d11_device(SDL_Renderer* renderer) {
        if (!renderer) return nullptr;
        const char* name = SDL_GetRendererName(renderer);
        if (!name || std::strcmp(name, "direct3d11") != 0) return nullptr;
        return SDL_GetPointerProperty(SDL_GetRendererProperties(renderer),
                                      SDL_PROP_RENDERER_D3D11_DEVICE_POINTER, nullptr);
    }

    // Called on the SDL render thread before writing any interop resource.
    bool begin_compute(SDL_Renderer* renderer) {
        if (!d3d11_device(renderer)) return false;
        return SDL_FlushRenderer(renderer);
    }

    // The backend owns the D3D11 texture until it replaces it. SDL holds a
    // separate ref while this wrapper exists. Output is full-resolution RGBA8
    // sRGB, already encoded by the shader. No scaling/filtering quality policy.
    bool draw(SDL_Renderer* renderer, void* d3d_texture, int width, int height,
              const SDL_FRect& destination) {
        if (!d3d_texture || width <= 0 || height <= 0) return false;
        if (wrapper_ && (renderer_ != renderer || resource_ != d3d_texture ||
                         width_ != width || height_ != height)) reset();
        if (!wrapper_) {
            const SDL_PropertiesID properties = SDL_CreateProperties();
            if (!properties) return false;
            const bool ready =
                SDL_SetNumberProperty(properties, SDL_PROP_TEXTURE_CREATE_FORMAT_NUMBER, SDL_PIXELFORMAT_RGBA32) &&
                SDL_SetNumberProperty(properties, SDL_PROP_TEXTURE_CREATE_ACCESS_NUMBER, SDL_TEXTUREACCESS_STATIC) &&
                SDL_SetNumberProperty(properties, SDL_PROP_TEXTURE_CREATE_WIDTH_NUMBER, width) &&
                SDL_SetNumberProperty(properties, SDL_PROP_TEXTURE_CREATE_HEIGHT_NUMBER, height) &&
                SDL_SetPointerProperty(properties, SDL_PROP_TEXTURE_CREATE_D3D11_TEXTURE_POINTER, d3d_texture);
            if (ready) wrapper_ = SDL_CreateTextureWithProperties(renderer, properties);
            SDL_DestroyProperties(properties);
            if (!wrapper_) return false;
            if (!SDL_SetTextureBlendMode(wrapper_, SDL_BLENDMODE_NONE) ||
                !SDL_SetTextureScaleMode(wrapper_, SDL_SCALEMODE_NEAREST)) {
                reset();
                return false;
            }
            renderer_ = renderer;
            resource_ = d3d_texture;
            width_ = width;
            height_ = height;
        }
        return SDL_RenderTexture(renderer, wrapper_, nullptr, &destination);
    }

    // The host calls this while its renderer is still alive, before resetting
    // either backend or changing renderers. SDL cleans up at renderer teardown.
    void reset() {
        if (wrapper_) SDL_DestroyTexture(wrapper_);
        wrapper_ = nullptr;
        renderer_ = nullptr;
        resource_ = nullptr;
        width_ = height_ = 0;
    }

    GpuPresentation() = default;
    GpuPresentation(const GpuPresentation&) = delete;
    GpuPresentation& operator=(const GpuPresentation&) = delete;
private:
    SDL_Texture* wrapper_ = nullptr;
    SDL_Renderer* renderer_ = nullptr;
    void* resource_ = nullptr;
    int width_ = 0, height_ = 0;
};
} // namespace crt
