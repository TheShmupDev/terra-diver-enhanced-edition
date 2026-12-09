#pragma once

#include "preferences.h"
#include <SDL3/SDL.h>
#include <string_view>

namespace setup::output_resolution {
enum Choice { Native, HD1080 };
inline constexpr const char* names[] = {"Native", "1080p"};
inline constexpr const char* env_key = "TERRA_OUTPUT_RESOLUTION";
inline constexpr const char* help =
    "1080p can improve performance on 4K displays.\n"
    "Applies next launch without changing your desktop resolution.";

inline int parse(std::string_view value) {
    return value == "1080p" ? HD1080 : Native;
}

inline int load(const std::filesystem::path& home) {
    return parse(Preferences(home / "launcher.ini").get("display", "output_resolution", ""));
}

inline void save(const std::filesystem::path& home, int choice) {
    Preferences settings(home / "launcher.ini");
    settings.set("display", "output_resolution", choice == HD1080 ? "1080p" : "native");
    settings.save();
}

inline bool use_child_environment(SDL_Environment* environment, int choice) {
    return choice == HD1080 || (environment && SDL_GetEnvironmentVariable(environment, env_key) != nullptr);
}

inline bool configure_child(SDL_Environment* environment, int choice) {
    // Pass a preset, not DPI-scaled window dimensions. The runtime determines
    // the physical-pixel output bounds on the game display.
    if (choice == HD1080)
        return environment && SDL_SetEnvironmentVariable(environment, env_key, "1080p", true);
    if (use_child_environment(environment, choice))
        return SDL_UnsetEnvironmentVariable(environment, env_key);
    return true;
}
} // namespace setup::output_resolution
