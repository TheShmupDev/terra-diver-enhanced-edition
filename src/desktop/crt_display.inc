// Included by the SDL host. Filtering finishes inside the existing presentation.
#include "crt_filters.h"
#include "crt_budget.h"
#include <memory>
#include <optional>
static const char* const crt_values[] = {"off", "lottes-fast", "royale"};
static const char* const crt_names[] = {"Off", "Lottes", "Royale"};
static int active_crt;
static terra_crt::FrameBudget crt_budget;
static bool crt_dirty = true, crt_unavailable;
static SDL_Texture* crt_texture;
static int crt_width, crt_height, crt_x, crt_y;
static std::unique_ptr<crt::Filter> crt_filter;

static void set_crt(int index) {
    active_crt = index;
    crt_budget.reset();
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

struct CrtBudgetSample {
    terra_crt::Quality quality;
    Uint64 started, filtered;
    int width, height;
};
static std::optional<CrtBudgetSample> crt_budget_sample;

static void crt_after_present(bool shown) {
    if (!crt_budget_sample) return;
    const auto sample = *crt_budget_sample;
    crt_budget_sample.reset();
    if (!shown) return;
    const bool software = [] {
        const char* name = SDL_GetRendererName(g_ren);
        return name && std::string_view(name) == "software";
    }();
    const bool include_present = terra_crt::account_present(software, active_vsync != 0);
    const Uint64 elapsed = include_present ? SDL_GetTicksNS() - sample.started : sample.filtered;
    const auto next = crt_budget.record(elapsed, video_frame_ns());
    const auto effective = sample.quality;
    if (next == effective) return;
    sat_note("CRT: %s too slow at %dx%d; using %s%s at the same picture size",
             crt_names[effective.mode], sample.width, sample.height, crt_names[next.mode],
             next.divisor > 1 ? " at reduced effect resolution" : "");
    if (next.mode == effective.mode)
        host_notify("CRT quality reduced for smooth play", "The same CRT filter and picture size are retained.");
    else
        host_notify("CRT filter reduced for smooth play", next.mode
            ? "Using Lottes at this picture size." : "CRT paused at this picture size.");
}

static bool draw_crt(const SDL_FRect& dest, bool playing) {
    if (!active_crt || !g_last || g_tex_w != g_last->w || g_tex_h != g_last->h || dest.w < 1 || dest.h < 1)
        return false;
    const int width = int(dest.w), height = int(dest.h);
    const auto effective = crt_budget.level(active_crt, width, height, g_last->w, g_last->h);
    if (!effective.mode) {
        SDL_UpdateTexture(g_tex, nullptr, g_last->px.data(), g_last->w * 4);
        return false;
    }
    const auto [w, h] = effective.divisor > 1
        ? terra_crt::reduced_size(width, height, g_last->w, g_last->h, effective.divisor)
        : std::pair{width, height};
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
            SDL_SetTextureScaleMode(crt_texture, effective.divisor > 1 ? SDL_SCALEMODE_LINEAR : SDL_SCALEMODE_NEAREST);
    }
    if (crt_texture && (crt_dirty || int(dest.x) != crt_x || int(dest.y) != crt_y)) {
        crt_dirty = true;
        void* pixels;
        int pitch;
        if (SDL_LockTexture(crt_texture, nullptr, &pixels, &pitch)) {
            try {
                if (!crt_filter)
                    crt_filter = std::make_unique<crt::Filter>();
                const auto started = SDL_GetTicksNS();
                crt_filter->render(effective.mode == 1 ? crt::Mode::Lottes : crt::Mode::Royale, g_last->px.data(),
                                   g_last->w, g_last->h, static_cast<uint32_t*>(pixels), w, h, pitch / 4,
                                   picture_scale != terra_picture::Fit, int(dest.x * w / width), int(dest.y * h / height));
                crt_x = int(dest.x);
                crt_y = int(dest.y);
                crt_dirty = false;
                if (playing && !sat_resuming())
                    crt_budget_sample = CrtBudgetSample{effective, started, SDL_GetTicksNS() - started, w, h};
            } catch (const std::bad_alloc&) {
                SDL_SetError("Not enough memory for the CRT picture");
            }
            SDL_UnlockTexture(crt_texture);
        }
    }
    if (!crt_dirty && SDL_RenderTexture(g_ren, crt_texture, nullptr, &dest))
        return true;
    crt_budget_sample.reset();
    sat_note("CRT filter unavailable at %dx%d: %s", w, h, SDL_GetError());
    crt_unavailable = true;
    crt_filter.reset();
    if (crt_texture)
        SDL_DestroyTexture(crt_texture);
    crt_texture = nullptr;
    SDL_UpdateTexture(g_tex, nullptr, g_last->px.data(), g_last->w * 4);
    return false;
}
