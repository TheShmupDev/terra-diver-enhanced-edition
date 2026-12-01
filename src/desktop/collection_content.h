#pragma once
#include <SDL3/SDL.h>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>

namespace terra_content {
inline std::filesystem::path preference() {
    char* path = SDL_GetPrefPath("TerraDiver", "Collection");
    if (!path) return {};
    auto file = std::filesystem::u8path(path) / "playstation-content";
    SDL_free(path);
    return file;
}

inline std::optional<bool> read() {
    std::ifstream in(preference());
    std::string value;
    if (std::getline(in, value)) {
        if (value == "enabled") return true;
        if (value == "skipped") return false;
    }
    return {};
}

inline bool save(bool enabled) {
    const auto file = preference();
    if (file.empty()) return false;
    auto tmp = file;
    tmp += "." + std::to_string(SDL_GetPerformanceCounter());
    std::ofstream out(tmp, std::ios::binary);
    out << (enabled ? "enabled\n" : "skipped\n");
    out.close();
    std::error_code error;
    if (out) {
        std::filesystem::rename(tmp, file, error);
        if (!error) return true;
    }
    std::filesystem::remove(tmp, error);
    return false;
}
}
