#pragma once
#include <SDL3/SDL.h>
#include <filesystem>
#include <stdexcept>
#include <string>
#ifdef _WIN32
#include <windows.h>
#endif

namespace setup {
SDL_Process *start_curl(const char *const *args, bool capture_output);
int curl_exit_code(SDL_Process *process, int status);

inline std::string system_curl() {
#ifdef _WIN32
    // SDL's environment keys are case-sensitive even when a Windows parent
    // supplies SYSTEMROOT. Use the system directory for curl and the updater.
    wchar_t system[MAX_PATH + 1];
    const UINT length = GetSystemDirectoryW(system, MAX_PATH + 1);
    if (!length || length > MAX_PATH) throw std::runtime_error("Windows system folder unavailable.");
    const auto path = (std::filesystem::path(system) / L"curl.exe").u8string();
    return {path.begin(), path.end()};
#else
    return "/usr/bin/curl";
#endif
}
}
