#pragma once

#include "launcher_layout.h"

#include <SDL3/SDL.h>
#include "imgui.h"

namespace setup {
// SDL/Windows reports window coordinates in pixels. Layout, drawing, mouse
// hit testing and IME must agree on one logical coordinate system.
class LauncherDpi {
    SDL_Window* window;
    SDL_Renderer* renderer;
    SDL_DisplayID display = 0;
    float dpi = 0.f;
    using ImeHook = decltype(ImGuiPlatformIO::Platform_SetImeDataFn);
    inline static ImeHook ime_hook = nullptr;
    inline static float scale = 1.f; // Only one launcher window/ImGui context.

    static void ime(ImGuiContext* ctx, ImGuiViewport* viewport, ImGuiPlatformImeData* data) {
        auto pixels = *data;
        pixels.InputPos.x *= scale;
        pixels.InputPos.y *= scale;
        pixels.InputLineHeight *= scale;
        ime_hook(ctx, viewport, &pixels);
    }

public:
    LauncherDpi(SDL_Window* window, SDL_Renderer* renderer) : window(window), renderer(renderer) {
        auto& platform = ImGui::GetPlatformIO();
        ime_hook = platform.Platform_SetImeDataFn;
        if (ime_hook) platform.Platform_SetImeDataFn = ime;
        // The optional backend cursor-warp feature expects native pixel units.
        // Keyboard/controller navigation itself does not need cursor warping.
        ImGui::GetIO().BackendFlags &= ~ImGuiBackendFlags_HasSetMousePos;
        refresh(true);
    }

    void refresh(bool first = false) {
        const auto monitor = SDL_GetDisplayForWindow(window);
        const float reported = SDL_GetWindowDisplayScale(window);
        if (!first && monitor == display && reported == dpi) return;
        display = monitor;
        dpi = reported;
        SDL_Rect work{};
        const bool have_work = SDL_GetDisplayUsableBounds(monitor, &work);
        const auto next = launcher_layout::fit(dpi, have_work ? work.w : launcher_layout::preferred_width,
                                               have_work ? work.h : launcher_layout::preferred_height);
        scale = next.scale;
        SDL_SetRenderScale(renderer, scale, scale);
        // Remove the previous monitor's minimum before shrinking on a move.
        SDL_SetWindowMinimumSize(window, next.minimum_width, next.minimum_height);
        if (first) {
            SDL_SetWindowSize(window, next.width, next.height);
            if (have_work)
                SDL_SetWindowPosition(window, work.x + (work.w - next.width) / 2,
                                      work.y + (work.h - next.height) / 2);
        } else if (have_work && !(SDL_GetWindowFlags(window) & (SDL_WINDOW_MAXIMIZED | SDL_WINDOW_MINIMIZED))) {
            int width = 0, height = 0;
            if (SDL_GetWindowSize(window, &width, &height) &&
                (width < next.minimum_width || height < next.minimum_height || width > work.w || height > work.h))
                SDL_SetWindowSize(window, std::clamp(width, next.minimum_width, work.w),
                                  std::clamp(height, next.minimum_height, work.h));
        }
    }

    void event(SDL_Event* event) const {
        // SDL only converts pointer events (including touch-generated mouse
        // events); all keys, text and controller events are unchanged.
        SDL_ConvertEventToRenderCoordinates(renderer, event);
    }

    void frame(ImGuiIO& io) const {
        io.DisplaySize.x /= scale;
        io.DisplaySize.y /= scale;
        io.DisplayFramebufferScale.x *= scale;
        io.DisplayFramebufferScale.y *= scale;
    }
};
}
