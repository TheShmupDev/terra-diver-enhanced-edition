#pragma once

#include <SDL3/SDL.h>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace terra_focus {
#ifdef _WIN32
// Windows runs a supervisor between the launcher and each playable process.
// Pass foreground permission to that specific child while the parent has it.
inline void allow_child(SDL_Process* child) {
    const auto pid = SDL_GetNumberProperty(SDL_GetProcessProperties(child), SDL_PROP_PROCESS_PID_NUMBER, 0);
    if (pid > 0) AllowSetForegroundWindow(static_cast<DWORD>(pid));
}
#endif

// Called once per new game window, after its final display mode is selected.
// A later Alt+Tab, minimize or focus loss belongs to the player.
inline void bring_forward(SDL_Window* window) {
    if (!SDL_GetHintBoolean(SDL_HINT_WINDOW_ACTIVATE_WHEN_RAISED, true)) return;
    SDL_RaiseWindow(window);
#ifdef _WIN32
    // On a cold restart the previous foreground process has already exited.
    // Use SDL's Windows fallback only if the normal handoff didn't take.
    const auto hwnd = static_cast<HWND>(SDL_GetPointerProperty(SDL_GetWindowProperties(window),
                                        SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr));
    if (hwnd && GetForegroundWindow() != hwnd && !SDL_GetHint(SDL_HINT_FORCE_RAISEWINDOW) &&
        SDL_SetHint(SDL_HINT_FORCE_RAISEWINDOW, "1")) {
        SDL_RaiseWindow(window);
        SDL_ResetHint(SDL_HINT_FORCE_RAISEWINDOW);
    }
#endif
}
}
