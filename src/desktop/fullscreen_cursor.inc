#include "fullscreen_cursor.h"
#include <cstdlib>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

static terra_cursor::Visibility cursor_visibility;
static bool cursor_ending;

#ifdef _WIN32
static terra_cursor::NativeVisibility<HCURSOR> native_cursor_visibility;

static bool cursor_over_foreground_client() {
    if (!g_win) return false;
    const auto hwnd = static_cast<HWND>(SDL_GetPointerProperty(SDL_GetWindowProperties(g_win),
                                         SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr));
    if (!hwnd || GetForegroundWindow() != hwnd) return false;
    POINT point{};
    if (!GetCursorPos(&point) || WindowFromPoint(point) != hwnd) return false;
    RECT client{};
    return ScreenToClient(hwnd, &point) && GetClientRect(hwnd, &client) && PtInRect(&client, point);
}
#endif

static void set_game_cursor(bool hide) {
    cursor_visibility.update(hide, SDL_CursorVisible, SDL_HideCursor, SDL_ShowCursor);
#ifdef _WIN32
    // With null/stale SDL mouse focus, SDL can flip its visibility flag
    // without updating the stationary Windows pointer. Apply only to our
    // exact foreground client; never change ShowCursor counts or position.
    native_cursor_visibility.update(hide, GetCursor(), cursor_over_foreground_client,
                                    [](HCURSOR cursor) { SetCursor(cursor); });
#endif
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
    terra_cursor::Context state{
        bool(flags & SDL_WINDOW_FULLSCREEN), bool(flags & SDL_WINDOW_INPUT_FOCUS),
        SDL_GetMouseFocus() == g_win,
        !(flags & (SDL_WINDOW_MINIMIZED | SDL_WINDOW_HIDDEN | SDL_WINDOW_OCCLUDED)),
        player_state::can_capture(), g_menu_open, cursor_ending || g_quitting
    };
#ifdef _WIN32
    if (!state.pointer_here && state.fullscreen && state.focused && state.available &&
        state.gameplay && !state.menu && !state.ending)
        state.pointer_here = cursor_over_foreground_client();
#endif
    set_game_cursor(terra_cursor::should_hide(state));
}
