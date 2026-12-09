// Included by the SDL host. Filtering finishes inside the existing presentation.
#include "crt_filters.h"
#include "crt_modes.h"
#include <memory>
#if defined(_WIN32) || defined(__APPLE__) || (defined(__linux__) && !defined(__ANDROID__))
#include "crt_lottes_gl.h"
#define TERRA_CRT_DESKTOP_GL 1
static crt::OpenGlCrt crt_lottes_gl;
static bool crt_gl_active;
#endif
#if defined(TERRA_HAVE_LOTTES_D3D11) || defined(TERRA_HAVE_ROYALE_D3D11)
#include "crt_gpu_preview.inc"
#endif
static constexpr auto& crt_values = terra_crt::keys;
static constexpr auto& crt_names = terra_crt::names;
static int active_crt;
static bool crt_dirty = true, crt_unavailable;
static SDL_Texture* crt_texture;
static int crt_width, crt_height, crt_x, crt_y;
static std::unique_ptr<crt::Filter> crt_filter;

static void set_crt(int index) {
#if defined(TERRA_HAVE_LOTTES_D3D11) || defined(TERRA_HAVE_ROYALE_D3D11)
    crt_gpu_preview.clear();
    crt_was_drawing_gpu = false;
#endif
#if defined(TERRA_CRT_DESKTOP_GL)
    crt_gl_active = false;
    // Don't retain Royale's full-size float intermediates after switching away.
    if (active_crt == terra_crt::Royale && index != active_crt) crt_lottes_gl.close();
#endif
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

static bool draw_crt(const terra_output::Rect& work, const SDL_FRect& dest) {
    if (!active_crt || !g_last || g_tex_w != g_last->w || g_tex_h != g_last->h || work.w < 1 || work.h < 1)
        return false;
#if defined(TERRA_HAVE_LOTTES_D3D11) || defined(TERRA_HAVE_ROYALE_D3D11)
    if (crt_gpu_preview.draw(g_ren, active_crt, g_last->px.data(), g_last->w, g_last->h, work, dest, crt_dirty)) {
        if (!crt_was_drawing_gpu) sat_note("CRT: full-quality %s on Direct3D 11 GPU", crt_names[active_crt]);
        crt_was_drawing_gpu = true;
        crt_dirty = false;
        return true;
    }
    if (crt_was_drawing_gpu) {
        crt_was_drawing_gpu = false;
        crt_dirty = true; // The reference texture does not contain the last GPU frame.
        sat_note("CRT: returning to full-quality %s on CPU", crt_names[active_crt]);
    }
#endif
#if defined(TERRA_CRT_DESKTOP_GL)
    const char* gpu_override = SDL_getenv("TERRA_CRT_GPU");
    const bool lite = active_crt == terra_crt::LottesLite;
    const bool royale = active_crt == terra_crt::Royale;
    if ((lite || royale || active_crt == terra_crt::Lottes) && (!gpu_override || std::strcmp(gpu_override, "0") != 0) &&
        crt_lottes_gl.draw(g_ren, g_last->px.data(), g_last->w, g_last->h, work.w, work.h, work.x, dest, crt_dirty, lite, royale, work.y)) {
        if (!crt_gl_active) sat_note("CRT: full-quality %s on OpenGL GPU", crt_names[active_crt]);
        crt_gl_active = true;
        crt_dirty = false;
        return true;
    }
    if (crt_gl_active) {
        crt_gl_active = false;
        crt_dirty = true;
        sat_note("CRT: returning to full-quality %s on CPU", crt_names[active_crt]);
    }
#endif
    const int w = work.w, h = work.h;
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
    if (crt_texture && (crt_dirty || work.x != crt_x || work.y != crt_y)) {
        crt_dirty = true;
        void* pixels;
        int pitch;
        if (SDL_LockTexture(crt_texture, nullptr, &pixels, &pitch)) {
            try {
                if (!crt_filter)
                    crt_filter = std::make_unique<crt::Filter>();
                const auto mode = active_crt == terra_crt::LottesLite ? crt::Mode::LottesLite :
                                  active_crt == terra_crt::Lottes ? crt::Mode::Lottes : crt::Mode::Royale;
                crt_filter->render(mode, g_last->px.data(),
                                   g_last->w, g_last->h, static_cast<uint32_t*>(pixels), w, h, pitch / 4,
                                   picture_scale != terra_picture::Fit, work.x, work.y);
                crt_x = work.x;
                crt_y = work.y;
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
