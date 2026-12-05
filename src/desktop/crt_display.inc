// Included by the SDL host. Filtering finishes inside the existing presentation.
#include "crt_filters.h"
#include <memory>
static const char* const crt_values[] = {"off", "lottes-fast", "royale"};
static const char* const crt_names[] = {"Off", "Lottes", "Royale"};
static int active_crt;
static bool crt_dirty = true, crt_unavailable;
static SDL_Texture* crt_texture;
static int crt_width, crt_height, crt_x, crt_y;
static std::unique_ptr<crt::Filter> crt_filter;

static void set_crt(int index) {
    active_crt = index;
    crt_dirty = true;
    crt_unavailable = false;
    if (crt_texture)
        SDL_DestroyTexture(crt_texture);
    crt_texture = nullptr;
    crt_filter.reset();
    if (!index && g_tex && g_last && g_last->w == g_tex_w && g_last->h == g_tex_h)
        SDL_UpdateTexture(g_tex, nullptr, g_last->px.data(), g_last->w * 4);
    g_settings.set("display", "crt_filter", crt_values[index]);
    host_settings_save();
}

static bool draw_crt(const SDL_FRect& dest) {
    if (!active_crt || !g_last || g_tex_w != g_last->w || g_tex_h != g_last->h || dest.w < 1 || dest.h < 1)
        return false;
    const int w = int(dest.w), h = int(dest.h);
    if (w != crt_width || h != crt_height)
        crt_unavailable = false;
    if (crt_unavailable) {
        SDL_UpdateTexture(g_tex, nullptr, g_last->px.data(), g_last->w * 4);
        return false;
    }
    if (!crt_texture || w != crt_width || h != crt_height) {
        if (crt_texture)
            SDL_DestroyTexture(crt_texture);
        crt_texture = SDL_CreateTexture(g_ren, SDL_PIXELFORMAT_XRGB8888, SDL_TEXTUREACCESS_STREAMING, w, h);
        crt_width = w;
        crt_height = h;
        crt_dirty = true;
        if (crt_texture)
            SDL_SetTextureScaleMode(crt_texture, SDL_SCALEMODE_NEAREST);
    }
    if (crt_texture && (crt_dirty || int(dest.x) != crt_x || int(dest.y) != crt_y)) {
        crt_dirty = true;
        void* pixels;
        int pitch;
        if (SDL_LockTexture(crt_texture, nullptr, &pixels, &pitch)) {
            try {
                if (!crt_filter)
                    crt_filter = std::make_unique<crt::Filter>();
                crt_filter->render(active_crt == 1 ? crt::Mode::Lottes : crt::Mode::Royale, g_last->px.data(),
                                   g_last->w, g_last->h, static_cast<uint32_t*>(pixels), w, h, pitch / 4,
                                   picture_scale != terra_picture::Fit, int(dest.x), int(dest.y));
                crt_x = int(dest.x);
                crt_y = int(dest.y);
                crt_dirty = false;
            } catch (const std::bad_alloc&) {
                SDL_SetError("Not enough memory for the CRT picture");
            }
            SDL_UnlockTexture(crt_texture);
        }
    }
    if (!crt_dirty && SDL_RenderTexture(g_ren, crt_texture, nullptr, &dest))
        return true;
    sat_note("CRT filter unavailable at %dx%d: %s", w, h, SDL_GetError());
    crt_unavailable = true;
    crt_filter.reset();
    if (crt_texture)
        SDL_DestroyTexture(crt_texture);
    crt_texture = nullptr;
    SDL_UpdateTexture(g_tex, nullptr, g_last->px.data(), g_last->w * 4);
    return false;
}
