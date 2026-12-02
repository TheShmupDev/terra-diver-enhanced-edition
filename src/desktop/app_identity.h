#pragma once

#include <SDL3/SDL_hints.h>
#include <SDL3/SDL_init.h>
#include <string>

inline constexpr char terra_game_title[] = "Terra Diver Enhanced Edition";

inline const std::string terra_play_label = std::string("Play ") + terra_game_title;

inline void terra_set_app_identity() {
#ifdef __linux__
    // Match the installed .desktop file so the compositor finds the icon for every game window.
    SDL_SetHint(SDL_HINT_APP_ID, "terra-diver-enhanced-edition");
#endif
    SDL_SetAppMetadata(terra_game_title, nullptr, "local.terradiver.native");
}
