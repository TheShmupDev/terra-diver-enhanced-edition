// Included in the SDL host so the pause menu and startup share the active state.
#include "app_identity.h"
#include "game_focus.h"
#include "../replay.h"
#include "../gameplay_speed.h"
#include "../stv/enhanced.h"
#include "../session_action.h"
#include "window_mode.h"
#include "picture_scale.h"
#include "output_resolution.h"
#include "../../setup/output_resolution.h"
#include "input_delay.h"
#include "window_size_runtime.inc"
#include <optional>

static void refresh_output_modes();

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

struct ShortcutOrigin {
    Mode mode = Windowed;
    terra_window_size::Size client;
    bool maximized = false;
};

static std::optional<ShortcutOrigin> shortcut_origin;

static void toggle_fullscreen_shortcut() {
    const auto now = current();
    if (now != Fullscreen) {
        const auto prior = ShortcutOrigin{now, now == Windowed ? terra_window_size::actual_size()
                                                              : terra_window_size::Size{},
                                         now == Windowed && bool(SDL_GetWindowFlags(g_win) & SDL_WINDOW_MAXIMIZED)};
        if (!try_mode(Fullscreen)) return;
        shortcut_origin = prior;
        terra_window_size::suppress_programmatic_size();
    } else {
        // A session started already in Fullscreen has no temporary prior mode.
        const auto prior = shortcut_origin.value_or(ShortcutOrigin{});
        if (!try_mode(prior.mode)) return;
        shortcut_origin.reset();
        terra_window_size::suppress_programmatic_size();
        if (prior.mode == Windowed) {
            using namespace terra_window_size;
            if (prior.maximized) {
                if (!(SDL_GetWindowFlags(g_win) & SDL_WINDOW_MAXIMIZED)) SDL_MaximizeWindow(g_win);
                SDL_SyncWindow(g_win);
                window_now_windowed(false);
            } else if (valid(prior.client) && actual_size() == prior.client) {
                window_now_windowed(false);
            } else if (valid(prior.client) && place_window(prior.client, work_area(g_win))) {
                window_now_windowed(false);
            } else {
                // If the original monitor disappeared or shrank, keep the
                // existing window-size safety rules instead of forcing it.
                window_now_windowed(true);
            }
        }
    }
    refresh_output_modes();
}

void select(Mode mode) {
    const auto previous = current();
    if (!try_mode(mode)) return;
    if (previous != mode) shortcut_origin.reset(); // A deliberate Graphics/F11 change overrides the temporary mode.

    if (previous != mode) {
        terra_window_size::suppress_programmatic_size();
        if (mode == Windowed) terra_window_size::window_now_windowed(true);
        refresh_output_modes();
    }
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
extern bool terra_early_sprites, terra_preview_sprites;
static bool input_delay_on() {
    return terra_input_delay::combined_on(terra_early_sprites, terra_preview_sprites);
}
static constexpr const auto& early_lag_label = terra_input_delay::label;
static bool configured_input_delay(const Settings& settings) {
    return terra_input_delay::from_settings(settings.get("display", terra_input_delay::key),
                                            settings.get("display", "early_sprites"),
                                            settings.get("display", "arcade_early_sprites"));
}
static bool configured_gameplay_speed(const Settings& settings) {
    return terra_speed_setting::from_settings(settings.get("game", terra_speed_setting::key),
                                                              settings.get("game", "no_slowdown"),
                                                              settings.get("game", "enhanced_no_slowdown"));
}
static bool boot_no_slowdown;
static void load_gameplay_speed(const Settings& settings) {
    using namespace terra_replay;
    const bool configured = configured_gameplay_speed(settings);
    boot_no_slowdown = configured;
    if (mode == Mode::Record) tape.no_slowdown = configured;
    terra_timing::no_slowdown = mode == Mode::Play ? tape.no_slowdown : configured;
}

static void set_fast_saturn_loading(bool enabled) {
    if (enabled == saturn_loading::enabled) return;
    g_settings.set("game", "saturn_fast_loading", enabled ? "true" : "false");
    if (host_settings_save()) saturn_loading::enabled = enabled;
    else {
        g_settings.set("game", "saturn_fast_loading", saturn_loading::enabled ? "true" : "false");
        host_notify("Could not save Fast Saturn loading", "Check write access to the settings file.");
    }
}

static bool replay_lag_setting(bool configured) {
    using namespace terra_replay;
    if (mode == Mode::Record) tape.early = configured;
    return mode == Mode::Play ? tape.early : configured;
}
static void set_early_sprites(bool enabled) {
    if (terra_replay::mode != terra_replay::Mode::Off) {
        host_notify("Replay timing is fixed", "Change this setting before recording.");
        return;
    }
    const auto previous = g_settings;
    const char* choice = enabled ? "true" : "false";
    g_settings.set("display", terra_input_delay::key, choice);
    g_settings.set("display", terra_input_delay::preview_key, choice);
    if (host_settings_save()) {
        terra_early_sprites = enabled;
        terra_preview_sprites = enabled;
    } else {
        g_settings = previous;
        host_notify("Could not save Reduce input delay", "Check write access to the settings file.");
    }
}
static terra_picture::Mode picture_scale;

static void set_picture_filter(SDL_Texture* texture) {
#if SDL_VERSION_ATLEAST(3, 4, 0)
    if (picture_scale != terra_picture::SquarePixels && picture_scale != terra_picture::SquarePixelsFit &&
        SDL_SetTextureScaleMode(texture, SDL_SCALEMODE_PIXELART)) return;
#endif
    SDL_SetTextureScaleMode(texture, SDL_SCALEMODE_NEAREST);
}

static setup::output_resolution::Mode output_preference, active_output_resolution;
static setup::output_resolution::DisplayModes output_display;
static std::filesystem::path launcher_profile_home() {
    // The launcher starts both games in the active profile, with --settings settings.ini.
    // A standalone game may opt in via its own existing launcher.ini but must not create
    // a second, unrelated profile just because its global fallback uses settings.ini too.
    if (g_cfg.settings.empty() || g_settings_path.empty()) return {};
    auto path = std::filesystem::u8path(g_settings_path);
    if (path.filename() != "settings.ini") return {};
    auto home = path.has_parent_path() ? path.parent_path() : std::filesystem::path(".");
    std::error_code error;
    if (g_cfg.settings == "settings.ini" || std::filesystem::is_regular_file(home / "launcher.ini", error))
        return home;
    return {};
}

static setup::output_resolution::Mode configured_output_resolution() {
    using namespace setup::output_resolution;
    if (const auto home = launcher_profile_home(); !home.empty()) {
        // A saved setting wins when a restarted engine inherits an earlier environment.
        const auto stored = setup::Preferences(home / "launcher.ini").get("display", "output_resolution", "");
        if (!stored.empty()) return terra_output::parse_mode(stored);
    }
    const auto* value = SDL_getenv(env_key);
    return terra_output::parse_mode(value ? value : "");
}

static terra_output::Picture picture_layout(int width, int height, int dots, int lines, bool pal,
                                           terra_picture::Mode mode) {
    // The preset sizes the picture calculations/CRT work; the physical drawable is unchanged.
    return terra_output::picture(width, height, dots, lines, pal, mode, active_output_resolution);
}

static SDL_FRect picture_rect(const terra_output::Rect& rect) {
    return {float(rect.x), float(rect.y), float(rect.w), float(rect.h)};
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

static void resolve_output_choice() {
    using namespace setup::output_resolution;
    active_output_resolution = terra_window::current() != terra_window::Windowed &&
                               available(output_display, output_preference) ? output_preference : native_mode;
    crt_dirty = true; // The normal GPU and CPU paths observe the next work size.
}

static void refresh_output_modes() {
    output_display = setup::output_resolution::modes_for_window(g_win);
    resolve_output_choice();
}

static int output_choice() {
    const auto at = std::find(output_display.modes.begin(), output_display.modes.end(), active_output_resolution);
    return at == output_display.modes.end() ? 0 : int(at - output_display.modes.begin()) + 1;
}

static setup::output_resolution::Mode output_mode_at(int index) {
    return index > 0 && size_t(index) <= output_display.modes.size() ?
        output_display.modes[size_t(index - 1)] : setup::output_resolution::native_mode;
}

static bool set_output_choice(setup::output_resolution::Mode choice) {
    using namespace setup::output_resolution;
    if (!available(output_display, choice)) return false;
    if (choice == output_preference) return true;
    const auto home = launcher_profile_home();
    if (!home.empty()) {
        try { save_mode(home, choice); }
        catch (const std::exception& error) {
            sat_note("Output resolution could not be saved: %s", error.what());
            host_notify("Output resolution could not be saved", "Check write access to the active profile.");
            return false; // The render path and selection keep the previous choice.
        }
    }
    output_preference = choice;
    resolve_output_choice();
    sat_note("Output resolution: %s%s", label(choice).c_str(), home.empty() ? " (current session only)" : "");
    return true;
}

static void setup_display_modes() {
    output_preference = configured_output_resolution();
    refresh_output_modes();
    active_crt = terra_crt::from_setting(g_settings.get("display", "crt_filter"));
    picture_scale = terra_picture::from_setting(g_settings.get("display", "picture_scale"));
    terra_early_sprites = replay_lag_setting(configured_input_delay(g_settings));
    terra_preview_sprites = g_settings.flag("display", "preview_sprites");
    adaptive_vsync = SDL_SetRenderVSync(g_ren, SDL_RENDERER_VSYNC_ADAPTIVE);
    int requested = mode_index(vsync_values, g_settings.get("display", "vsync"));
    if (requested == 2 && !adaptive_vsync) {
        sat_note("Adaptive VSync unavailable with %s; selecting On", SDL_GetRendererName(g_ren));
        requested = 1;
    }
    if (!set_vsync(requested) && !set_vsync(0)) sat_note("Using renderer default VSync");
#if defined(__APPLE__)
    extern void terra_install_mac_escape(SDL_Window*);
    terra_install_mac_escape(g_win);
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
        if (!reflex::set_mode(mode) && mode != reflex::Off && !reflex::set_mode(reflex::On))
            reflex::set_mode(reflex::Off);
    }
    terra_focus::bring_forward(g_win);
}
