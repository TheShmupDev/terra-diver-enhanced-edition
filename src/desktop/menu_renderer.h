#pragma once

#include <SDL3/SDL.h>
#include "imgui.h"
#include "imgui_impl_sdlrenderer3.h"

namespace terra_menu {
inline void render(SDL_Renderer* renderer) {
    // ImGui's SDL renderer scales clip rectangles but submits vertices in
    // window coordinates. Let SDL scale both together, including after a
    // monitor change. Keep the game's renderer state intact on return.
    auto* data = ImGui::GetDrawData();
    const auto scale = data->FramebufferScale;
    float x = 1.f, y = 1.f;
    SDL_GetRenderScale(renderer, &x, &y);
    const bool change = x != scale.x || y != scale.y;
    if (change) SDL_SetRenderScale(renderer, scale.x, scale.y);
    ImGui_ImplSDLRenderer3_RenderDrawData(data, renderer);
    if (change) SDL_SetRenderScale(renderer, x, y);
}
}
