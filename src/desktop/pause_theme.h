#pragma once
#include <SDL3/SDL.h>

// Midnight blue instrument panels, orange lock-on markers and warm ivory lettering.
namespace pause_theme {
inline constexpr SDL_FColor panel{.045f, .065f, .105f, 1}, header{.085f, .13f, .20f, 1};
inline constexpr SDL_FColor field{.115f, .16f, .225f, 1}, well{.055f, .09f, .145f, 1};
inline constexpr SDL_FColor ink{1.f, .976f, .92f, 1}, muted{.77f, .83f, .88f, 1};
inline constexpr SDL_FColor highlight{.40f, 1.f, .88f, 1};
inline constexpr SDL_FColor gold{1.f, .764f, .35f, 1}, ember{.94f, .32f, .16f, 1};
inline constexpr SDL_FColor focus{.32f, .16f, .105f, 1}, line{.28f, .36f, .46f, 1};
}
