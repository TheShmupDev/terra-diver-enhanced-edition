#pragma once

#include "preferences.h"
#include <SDL3/SDL.h>
#include <string_view>

namespace setup::renderer_preference {
inline constexpr const char* names[] = {"Auto", "Direct3D 11", "OpenGL"};
inline constexpr const char* keys[] = {"auto", "direct3d11", "opengl"};
inline constexpr const char* help =
    "Direct3D 11 and OpenGL can run CRT filters on the GPU.\n"
    "Try OpenGL if audio crackles or motion stutters.\n"
    "Applies next time you start the game.";

inline constexpr const char* driver(int choice) {
    return choice > 0 && choice < 3 ? keys[choice] : nullptr;
}

inline int parse(std::string_view value) {
    for (int i = 1; i < 3; ++i)
        if (value == keys[i]) return i;
    return 0;
}

// The game reads settings.ini. Keep this launcher-only choice out of it.
inline int load(const std::filesystem::path& home) {
    return parse(Preferences(home / "launcher.ini").get("display", "renderer", keys[0]));
}

inline void save(const std::filesystem::path& home, int choice) {
    Preferences settings(home / "launcher.ini");
    settings.set("display", "renderer", driver(choice) ? driver(choice) : keys[0]);
    settings.save();
}

inline bool configure_child(SDL_Environment* environment, int choice) {
    const char* selected = driver(choice);
    // Every launch starts with a fresh inherited environment. Do not touch an
    // external SDL_RENDER_DRIVER in Auto, or set it in the launcher itself.
    return !selected || (environment && SDL_SetEnvironmentVariable(environment, SDL_HINT_RENDER_DRIVER, selected, true));
}
} // namespace setup::renderer_preference
