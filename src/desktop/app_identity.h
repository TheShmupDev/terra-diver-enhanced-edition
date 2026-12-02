#pragma once

#include <SDL3/SDL_init.h>
#include <string>

inline constexpr char terra_game_title[] = "Terra Diver Enhanced Edition";

inline const std::string terra_play_label = std::string("Play ") + terra_game_title;

inline void terra_set_app_identity() {
    SDL_SetAppMetadata(terra_game_title, nullptr, "local.terradiver.native");
}
