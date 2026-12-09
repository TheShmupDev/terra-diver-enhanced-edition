#include "../../setup/renderer_preference.h"

static int renderer_choice;
static bool renderer_external_override;
static bool renderer_can_select() {
#ifdef _WIN32
    return !launcher_profile_home().empty();
#else
    return false;
#endif
}

static void configure_game_renderer() {
    if (!renderer_can_select()) return;
    namespace renderer = setup::renderer_preference;
    renderer_choice = renderer::load(launcher_profile_home());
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
        return true;
    } catch (const std::exception&) {
        host_notify("Renderer could not be saved", "Check write access to the launcher settings.");
        return false;
    }
}

static std::string game_renderer_help() {
    return "Active: " + setup::renderer_preference::active_label(SDL_GetRendererName(g_ren)) +
        (renderer_external_override ? ". Launch override in use. Saved choice applies without the override."
                                    : ". Saved choice applies when you next start the game.");
}
