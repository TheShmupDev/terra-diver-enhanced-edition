#pragma once
#include <SDL3/SDL.h>
#include <filesystem>
#include <stdexcept>
#include <string>

namespace setup {
inline std::string system_curl() {
#ifdef _WIN32
    const char *system = SDL_getenv("SystemRoot");
    if (!system) throw std::runtime_error("Windows system folder unavailable.");
    return (std::filesystem::u8path(system) / "System32/curl.exe").u8string();
#else
    return "/usr/bin/curl";
#endif
}
}
