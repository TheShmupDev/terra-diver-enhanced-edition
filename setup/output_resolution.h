#pragma once

#include "preferences.h"
#include "../src/desktop/output_resolution.h"
#include <SDL3/SDL.h>
#include <string_view>

namespace setup::output_resolution {
enum Choice { Native, HD1080 };
inline constexpr const char* names[] = {"Native", "1080p"};
inline constexpr const char* env_key = "TERRA_OUTPUT_RESOLUTION";
inline constexpr const char* help =
    "1080p can improve performance on 4K displays.\n"
    "Applies next launch without changing your desktop resolution.";

using Mode = terra_output::ModeSize;
using terra_output::label;
using terra_output::native_mode;
struct DisplayModes {
    SDL_DisplayID id = 0;
    Mode desktop;
    std::vector<Mode> modes;
};

inline DisplayModes modes_for_window(SDL_Window* window) {
    DisplayModes result;
    result.id = window ? SDL_GetDisplayForWindow(window) : 0;
    if (!result.id) result.id = SDL_GetPrimaryDisplay();
    if (!result.id) return result;
    if (const auto* desktop = SDL_GetDesktopDisplayMode(result.id))
        result.desktop = {desktop->w, desktop->h};
    int count = 0;
    if (auto** reported = SDL_GetFullscreenDisplayModes(result.id, &count)) {
        for (int i = 0; i < count; ++i)
            if (const auto* mode = reported[i]) result.modes.push_back({mode->w, mode->h});
        SDL_free(reported);
    }
    result.modes = terra_output::distinct_modes(std::move(result.modes));
    return result;
}

inline bool available(const DisplayModes& display, Mode mode) {
    return mode == native_mode || std::find(display.modes.begin(), display.modes.end(), mode) != display.modes.end();
}

inline Mode load_mode(const std::filesystem::path& home) {
    return terra_output::parse_mode(Preferences(home / "launcher.ini").get("display", "output_resolution", ""));
}

inline void save_mode(const std::filesystem::path& home, Mode mode) {
    Preferences prefs(home / "launcher.ini");
    prefs.set("display", "output_resolution", mode == native_mode ? "native" : label(mode));
    prefs.save();
}

inline bool use_child_mode_environment(SDL_Environment* environment, Mode mode) {
    return mode != native_mode || (environment && SDL_GetEnvironmentVariable(environment, env_key) != nullptr);
}

inline bool configure_child_mode(SDL_Environment* environment, Mode mode) {
    if (mode != native_mode)
        return environment && SDL_SetEnvironmentVariable(environment, env_key, label(mode).c_str(), true);
    if (use_child_mode_environment(environment, mode)) return SDL_UnsetEnvironmentVariable(environment, env_key);
    return true;
}

// Legacy two-choice launcher callers use these wrappers until their selector is replaced.
inline int parse(std::string_view value) {
    return terra_output::parse_mode(value) == terra_output::full_hd ? HD1080 : Native;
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
