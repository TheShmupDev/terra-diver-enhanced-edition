#pragma once

#include "window_size.h"
#include <SDL3/SDL.h>

namespace terra_window_size {
struct WorkArea {
    SDL_Rect bounds{};
    int left = 8, right = 8, top = 48, bottom = 16;
    Size client() const {
        return {std::max(0, bounds.w - left - right), std::max(0, bounds.h - top - bottom)};
    }
};

// SDL_GetDisplayUsableBounds and SDL_SetWindowSize use SDL screen/window
// coordinates rather than framebuffer pixels. Never multiply by display scale.
inline WorkArea work_area(SDL_Window* window) {
    WorkArea area;
    auto display = window ? SDL_GetDisplayForWindow(window) : 0;
    if (!display) display = SDL_GetPrimaryDisplay();
    if (!display || !SDL_GetDisplayUsableBounds(display, &area.bounds)) return area;
    int top, left, bottom, right;
    if (window && !(SDL_GetWindowFlags(window) & SDL_WINDOW_FULLSCREEN) &&
        SDL_GetWindowBordersSize(window, &top, &left, &bottom, &right)) {
        area = {area.bounds, std::max(0, left), std::max(0, right),
                std::max(0, top), std::max(0, bottom)};
    }
    return area;
}
inline Size usable_client(SDL_Window* window) { return work_area(window).client(); }
}
