// Included in the SDL host so the pause menu and startup share the active state.
#include "app_identity.h"
#include "window_mode.h"

namespace terra_window {
Mode current() {
    if (!(SDL_GetWindowFlags(g_win) & SDL_WINDOW_FULLSCREEN)) return Windowed;
    return SDL_GetWindowFullscreenMode(g_win) ? Fullscreen : Borderless;
}

static bool apply(Mode mode) {
    if (current() == mode) return true;
    if (mode != Windowed) {
        SDL_DisplayMode exclusive{};
        if (mode == Fullscreen) {
            const SDL_DisplayID display = SDL_GetDisplayForWindow(g_win);
            const auto* desktop = SDL_GetDesktopDisplayMode(display);
            if (!desktop || !SDL_GetClosestFullscreenDisplayMode(display, desktop->w, desktop->h,
                    desktop->refresh_rate, true, &exclusive)) return false;
        }
        if (!SDL_SetWindowFullscreenMode(g_win, mode == Fullscreen ? &exclusive : nullptr)) return false;
    }
    return SDL_SetWindowFullscreen(g_win, mode != Windowed) && SDL_SyncWindow(g_win) && current() == mode;
}

static bool try_mode(Mode mode) {
    const Mode previous = current();
    if (apply(mode)) return true;
    sat_note("Window mode %s unavailable: %s", names[mode], SDL_GetError());
    // SDL can leave fullscreen when the display driver rejects an exclusive mode.
    if (!apply(previous)) sat_note("Could not restore %s: %s", names[previous], SDL_GetError());
    host_notify("Window mode unavailable", names[mode]);
    return false;
}

void select(Mode mode) {
    if (!try_mode(mode)) return;
    g_settings.set("display", "fullscreen", mode == Windowed ? "false" : "true");
    if (mode != Windowed)
        g_settings.set("display", "exclusive_fullscreen", mode == Fullscreen ? "true" : "false");
    if (!host_settings_save()) host_notify("Window mode could not be saved", "Check write access to the settings file.");
}
}

static const char* const vsync_values[] = {"off", "on", "adaptive"};
static const char* const vsync_names[] = {"Off", "On", "Adaptive"};
static const char* const reflex_values[] = {"off", "on", "boost"};
static const char* const reflex_names[] = {"Off", "On", "Boost"};
extern bool terra_early_sprites;
#ifdef TERRA_STV
static constexpr const char* early_sprite_setting = "arcade_early_sprites";
static constexpr const char* early_lag_label = "Reduce sprite lag";
#else
static constexpr const char* early_sprite_setting = "early_sprites";
static constexpr const char* early_lag_label = "Reduce input lag";
#endif
static void set_early_sprites(bool enabled) {
    terra_early_sprites = enabled;
    g_settings.set("display", early_sprite_setting, enabled ? "true" : "false");
    host_settings_save();
}
static bool integer_picture;

static void set_picture_filter(SDL_Texture* texture) {
#if SDL_VERSION_ATLEAST(3, 4, 0)
    if (!integer_picture && SDL_SetTextureScaleMode(texture, SDL_SCALEMODE_PIXELART)) return;
#endif
    SDL_SetTextureScaleMode(texture, SDL_SCALEMODE_NEAREST);
}

static SDL_FRect picture_rect(int width, int height, int dots, int lines, bool pal, bool integer) {
    const int tv_lines = pal ? std::max(lines, lines > 256 ? 512 : 256) : lines;
    int w = width, h = width * 3 / 4;
    if (h > height) { h = height; w = height * 4 / 3; }
    h = h * lines / tv_lines;
    if (integer) {
        // An interlaced field has twice the lines, a high-resolution field twice the dots.
        const int source_w = dots * (dots <= 352 && lines > 256 ? 2 : 1);
        const int source_h = tv_lines * (dots > 352 && lines <= 256 ? 2 : 1);
        const int scale = std::min(width / source_w, height / source_h);
        if (scale) { w = source_w * scale; h = source_h * scale; }
        else {
            w = width;
            h = w * source_h / source_w;
            if (h > height) { h = height; w = h * source_w / source_h; }
        }
        h = h * lines / tv_lines;
    }
    return {float((width - w) / 2), float((height - h) / 2), float(w), float(h)};
}

static int active_vsync;
static bool adaptive_vsync;

static int mode_index(const char* const (&values)[3], const std::string& value) {
    auto at = std::find(std::begin(values), std::end(values), value);
    return at == std::end(values) ? 0 : int(at - std::begin(values));
}

static bool set_vsync(int index) {
    const int interval[] = {SDL_RENDERER_VSYNC_DISABLED, 1, SDL_RENDERER_VSYNC_ADAPTIVE};
    if (!SDL_SetRenderVSync(g_ren, interval[index])) {
        sat_note("VSync %s unavailable: %s", vsync_names[index], SDL_GetError());
        return false;
    }
    active_vsync = index;
    sat_note("VSync %s", vsync_names[index]);
    return true;
}

#include "crt_display.inc"

static void setup_display_modes() {
    active_crt = mode_index(crt_values, g_settings.get("display", "crt_filter"));
    integer_picture = g_settings.get("display", "picture_scale") == "integer";
    terra_early_sprites = g_settings.flag("display", early_sprite_setting);
    adaptive_vsync = SDL_SetRenderVSync(g_ren, SDL_RENDERER_VSYNC_ADAPTIVE);
    int requested = mode_index(vsync_values, g_settings.get("display", "vsync"));
    if (requested == 2 && !adaptive_vsync) {
        sat_note("Adaptive VSync unavailable with %s; selecting On", SDL_GetRendererName(g_ren));
        requested = 1;
    }
    if (!set_vsync(requested) && !set_vsync(0)) sat_note("Using renderer default VSync");
#if defined(__APPLE__)
    if (!std::strcmp(SDL_GetRendererName(g_ren), "metal")) {
        extern void terra_limit_metal_drawables(SDL_Renderer*);
        terra_limit_metal_drawables(g_ren);
    }
#endif
    auto* gpu = static_cast<SDL_GPUDevice*>(SDL_GetPointerProperty(SDL_GetRendererProperties(g_ren),
                                               SDL_PROP_RENDERER_GPU_DEVICE_POINTER, nullptr));
    if (gpu && !SDL_SetGPUAllowedFramesInFlight(gpu, 1)) sat_note("SDL GPU queue: %s", SDL_GetError());
    if (reflex::open(g_ren)) {
        auto mode = static_cast<reflex::Mode>(mode_index(reflex_values, g_settings.get("display", "reflex")));
        if (!reflex::set_mode(mode) && !reflex::set_mode(reflex::On)) reflex::set_mode(reflex::Off);
    }
}
