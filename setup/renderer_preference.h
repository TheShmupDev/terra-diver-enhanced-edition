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

// Shared by the launcher and both game editions. This is not a replay setting.
inline int load(const std::filesystem::path& home) {
    return parse(Preferences(home / "launcher.ini").get("display", "renderer", keys[0]));
}

inline void save(const std::filesystem::path& home, int choice) {
    Preferences settings(home / "launcher.ini");
    settings.set("display", "renderer", driver(choice) ? driver(choice) : keys[0]);
    settings.save();
}

inline bool external_override() {
    const auto* value = SDL_GetHint(SDL_HINT_RENDER_DRIVER);
    return value && *value;
}

inline const char* startup_driver(int choice, bool override_present) {
    return override_present ? nullptr : driver(choice);
}

inline std::string active_label(const char* driver_name) {
    const std::string_view value = driver_name ? driver_name : "";
    if (value == keys[1]) return names[1];
    if (value == keys[2]) return names[2];
    if (value == "direct3d12") return "Direct3D 12";
    if (value == "direct3d") return "Direct3D 9";
    if (value == "metal") return "Metal";
    if (value == "software") return "Software";
    if (value == "gpu") return "SDL GPU";
    if (value == "vulkan") return "Vulkan";
    return value.empty() ? "Unknown" : std::string(value);
}
} // namespace setup::renderer_preference
