#include "../../setup/renderer_preference.h"

#if defined(SDL_PLATFORM_MACOS)
#include "mac_crt_renderer.h"
#endif

static int renderer_choice, renderer_boot_choice;
static bool renderer_save_failed;
static bool renderer_external_override;
static bool renderer_can_select() {
#ifdef _WIN32
    return !launcher_profile_home().empty();
#else
    return false;
#endif
}

static void configure_game_renderer() {
#if defined(SDL_PLATFORM_MACOS)
    // SDL normally chooses Metal on Mac. Its CRT path is the full CPU reference;
    // the compatibility GL renderer has real full-quality GPU implementations.
    // Choose the existing GPU path before creating the *game* window only.
    const auto preferred = terra_mac_crt::preference(
        terra_crt::from_setting(g_settings.get("display", "crt_filter")),
        SDL_GetHint(SDL_HINT_RENDER_DRIVER), SDL_getenv("TERRA_CRT_GPU"),
        SDL_GetNumRenderDrivers(), [](int i) { return SDL_GetRenderDriver(i); });
    if (!preferred.empty())
        SDL_SetHintWithPriority(SDL_HINT_RENDER_DRIVER, preferred.c_str(), SDL_HINT_DEFAULT);
#endif
    if (!renderer_can_select()) return;
    namespace renderer = setup::renderer_preference;
    renderer_choice = renderer_boot_choice = renderer::load(launcher_profile_home());
    renderer_external_override = renderer::external_override();
    if (const char* driver = renderer::startup_driver(renderer_choice, renderer_external_override))
        SDL_SetHint(SDL_HINT_RENDER_DRIVER, driver);
}

static bool save_game_renderer(int choice) {
    if (!renderer_can_select()) return false;
    if (choice == renderer_choice) return true;
    try {
        setup::renderer_preference::save(launcher_profile_home(), choice);
        renderer_choice = choice;
        renderer_save_failed = false;
        return true;
    } catch (const std::exception&) {
        renderer_save_failed = true;
        host_notify("Renderer could not be saved", "Check write access to the launcher settings.");
        return false;
    }
}

static bool renderer_driver_available(const char* driver) {
    if (!driver) return true; // Auto uses SDL's normal selection.
    for (int i = 0; i < SDL_GetNumRenderDrivers(); ++i)
        if (const char* name = SDL_GetRenderDriver(i); name && std::string_view(name) == driver)
            return true;
    return false;
}

static bool renderer_restart_pending() {
    const auto* next = setup::renderer_preference::driver(renderer_choice);
    const auto* active = SDL_GetRendererName(g_ren);
    return !renderer_save_failed && !renderer_external_override && terra_session::can_restart() &&
        renderer_can_select() && renderer_choice != renderer_boot_choice &&
        (!next || !active || std::string_view(active) != next) && renderer_driver_available(next);
}

static bool renderer_restart_saved() {
    if (!renderer_restart_pending()) return false;
    const auto home = launcher_profile_home();
    if (!home.empty() && setup::Preferences(home / "launcher.ini").get("display", "renderer", "") ==
            setup::renderer_preference::keys[renderer_choice]) return true;
    renderer_save_failed = true;
    host_notify("Renderer preference changed on disk", "Choose the renderer again or relaunch from the launcher.");
    return false;
}

static std::string game_renderer_help() {
    const auto current = "Active: " + setup::renderer_preference::active_label(SDL_GetRendererName(g_ren));
    if (renderer_external_override) return current + ". Launch override in use.";
    if (!renderer_driver_available(setup::renderer_preference::driver(renderer_choice)))
        return current + ". Saved renderer is unavailable here.";
    if (renderer_restart_pending()) return current + ". Restart ends the current credit or replay.";
    return current + ". Saved choice applies when you next start the game.";
}
