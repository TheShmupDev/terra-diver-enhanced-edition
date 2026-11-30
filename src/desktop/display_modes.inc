// Included in the SDL host so the pause menu and startup share the active state.
static const char* const vsync_values[] = {"off", "on", "adaptive"};
static const char* const vsync_names[] = {"Off", "On", "Adaptive"};
static const char* const reflex_values[] = {"off", "on", "boost"};
static const char* const reflex_names[] = {"Off", "On", "Boost"};
extern bool terra_early_sprites;
static void set_early_sprites(bool enabled) {
    terra_early_sprites = enabled;
    g_settings.set("display", "early_sprites", enabled ? "true" : "false");
    host_settings_save();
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

static void setup_display_modes() {
    terra_early_sprites = g_settings.flag("display", "early_sprites");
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
