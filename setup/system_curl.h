#pragma once
#include <SDL3/SDL.h>
#include <filesystem>
#include <stdexcept>
#include <string>

namespace setup {
SDL_Process *start_curl(const char *const *args, bool capture_output);
int curl_exit_code(SDL_Process *process, int status);

inline std::string system_curl() {
#ifdef _WIN32
    const char *system = SDL_getenv("SystemRoot");
    if (!system) throw std::runtime_error("Windows system folder unavailable.");
    const auto path = (std::filesystem::u8path(system) / "System32/curl.exe").u8string();
    return {path.begin(), path.end()};
#else
    return "/usr/bin/curl";
#endif
}
}
