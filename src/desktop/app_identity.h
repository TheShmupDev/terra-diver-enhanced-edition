#pragma once

#include <SDL3/SDL_init.h>

inline constexpr char terra_game_title[] = "Terra Diver Enhanced Edition";

inline void terra_set_app_identity() {
    SDL_SetAppMetadata(terra_game_title, nullptr, "local.terradiver.native");
}
