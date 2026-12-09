#include "fullscreen_cursor.h"
#include <cstdlib>

static terra_cursor::Visibility cursor_visibility;
static bool cursor_ending;

static void set_game_cursor(bool hide) {
    cursor_visibility.update(hide, SDL_CursorVisible, SDL_HideCursor, SDL_ShowCursor);
}

static void restore_game_cursor() {
    if (SDL_WasInit(SDL_INIT_VIDEO)) set_game_cursor(false);
}

static void update_game_cursor() {
    if (!g_win) return;
    [[maybe_unused]] static const int exit_handler = std::atexit(restore_game_cursor);
    const auto flags = SDL_GetWindowFlags(g_win);
    // Windowed and title/attract scenes are unchanged. Any pause screen,
    // including keyboard-opened screens, can immediately be used by mouse.
    const terra_cursor::Context state{
        bool(flags & SDL_WINDOW_FULLSCREEN), bool(flags & SDL_WINDOW_INPUT_FOCUS),
        SDL_GetMouseFocus() == g_win,
        !(flags & (SDL_WINDOW_MINIMIZED | SDL_WINDOW_HIDDEN | SDL_WINDOW_OCCLUDED)),
        player_state::can_capture(), g_menu_open, cursor_ending || g_quitting
    };
    set_game_cursor(terra_cursor::should_hide(state));
}
