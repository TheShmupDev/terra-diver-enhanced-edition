#pragma once

#include <filesystem>
#include <fstream>

namespace terra_oubu {
inline constexpr char checkbox_label[] = "Use Oubu ship";
inline constexpr char pilot_hint[] = "Select the second pilot to fly Oubu.";
inline constexpr char preference_file[] = "oubu-ship";

inline bool enabled(const std::filesystem::path& profile) {
    std::error_code error;
    return !profile.empty() && std::filesystem::is_regular_file(profile / preference_file, error);
}

// An empty marker remembers the checkbox without touching the engines' settings or saves.
inline bool remember(const std::filesystem::path& profile, bool checked) {
    if (profile.empty()) return false;
    const auto marker = profile / preference_file;
    if (checked) return std::ofstream(marker, std::ios::app).is_open();
    std::error_code error;
    std::filesystem::remove(marker, error);
    return !error;
}
}
