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
static terra_cursor::PausePointer pause_pointer;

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

static terra_cursor::Context game_cursor_context() {
    const auto flags = SDL_GetWindowFlags(g_win);
    terra_cursor::Context state{
        bool(flags & SDL_WINDOW_FULLSCREEN), bool(flags & SDL_WINDOW_INPUT_FOCUS),
        SDL_GetMouseFocus() == g_win,
        !(flags & (SDL_WINDOW_MINIMIZED | SDL_WINDOW_HIDDEN | SDL_WINDOW_OCCLUDED)),
        g_menu_open || native_pointer_menu(), cursor_ending || g_quitting, pause_pointer.visible()
    };
#ifdef _WIN32
    if (!state.pointer_here && (state.fullscreen || state.menu) && state.focused &&
        state.available && !state.ending)
        state.pointer_here = cursor_over_foreground_client();
#endif
    return state;
}

static bool observe_pause_cursor_event(const SDL_Event& event) {
    if (!g_win) return false;
    const bool menu = g_menu_open || native_pointer_menu();
    pause_pointer.sync(menu, SDL_GetTicksNS());
    if (!menu) return false;
    const auto window_id = SDL_GetWindowID(g_win);
    if (event.type == SDL_EVENT_WINDOW_MOUSE_ENTER || event.type == SDL_EVENT_WINDOW_FOCUS_GAINED ||
        event.type == SDL_EVENT_WINDOW_FOCUS_LOST || event.type == SDL_EVENT_WINDOW_MOUSE_LEAVE ||
        event.type == SDL_EVENT_WINDOW_MINIMIZED || event.type == SDL_EVENT_WINDOW_HIDDEN) {
        if (event.window.windowID == window_id) pause_pointer.discard_through(SDL_GetTicksNS());
        return false;
    }
    if (event.type != SDL_EVENT_MOUSE_MOTION || event.motion.windowID != window_id) return false;
    const auto& move = event.motion;
    // Stationary events and synthesized touch/pen are not mouse movement.
    if ((!move.xrel && !move.yrel) || move.which == SDL_TOUCH_MOUSEID || move.which == SDL_PEN_MOUSEID) return false;
    const auto state = game_cursor_context();
    int w = 0, h = 0;
    if (!SDL_GetWindowSize(g_win, &w, &h)) return false;
    const bool inside = state.focused && state.available && state.pointer_here &&
        !state.ending && move.x >= 0 && move.y >= 0 && move.x < w && move.y < h;
    return pause_pointer.moved(move.timestamp, true, inside);
}

static void update_game_cursor() {
    if (!g_win) return;
    [[maybe_unused]] static const int exit_handler = std::atexit(restore_game_cursor);
    pause_pointer.sync(g_menu_open || native_pointer_menu(), SDL_GetTicksNS());
    set_game_cursor(terra_cursor::should_hide(game_cursor_context()));
}
