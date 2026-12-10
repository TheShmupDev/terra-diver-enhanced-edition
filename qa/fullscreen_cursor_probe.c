// Offscreen SDL adapter: simulate focus/minimize without any real desktop interaction.
#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdlib.h>

#ifdef __APPLE__
static SDL_Window* game_window;
static int marker(void) {
    const char* path = SDL_getenv("TERRA_QA_CURSOR_CONTEXT");
    FILE* f = path ? fopen(path, "r") : NULL;
    if (!f) return 0;
    int code=fgetc(f);
    fclose(f);
    return code;
}
static SDL_WindowFlags flags(SDL_Window* window) {
    game_window = window;
    SDL_WindowFlags f = SDL_GetWindowFlags(window);
    int code = marker();
    if (code=='q') {
        static bool sent;
        if (!sent) {
            sent = true;
            SDL_Event event={0}; event.type=SDL_EVENT_QUIT;
            SDL_PushEvent(&event);
        }
    }
    if (code=='c') {
        static bool sent_click;
        if (!sent_click) {
            sent_click = true;
            int w,h;
            SDL_GetWindowSize(window,&w,&h);
            SDL_Event event={0};
            event.type=SDL_EVENT_MOUSE_BUTTON_DOWN;
            event.button.button=SDL_BUTTON_LEFT;
            event.button.windowID=SDL_GetWindowID(window);
            event.button.x=w*.5f;
            event.button.y=h*.17f;
            SDL_PushEvent(&event);
        }
    }
    static int prev_motion;
    if (code != prev_motion && (code=='x' || code=='s' || code=='w' || code=='o' || code=='t')) {
        int w,h;
        SDL_GetWindowSize(window,&w,&h);
        SDL_Event event={0};
        event.type=SDL_EVENT_MOUSE_MOTION;
        event.motion.windowID=SDL_GetWindowID(window);
        event.motion.timestamp=code=='w' ? 1 : SDL_GetTicksNS();
        event.motion.which=code=='t' ? SDL_TOUCH_MOUSEID : 1;
        event.motion.x=code=='o' ? (float) w+2 : w*.4f;
        event.motion.y=h*.5f;
        event.motion.xrel=code=='s' ? 0 : 3;
        SDL_PushEvent(&event);
    }
    prev_motion=code;
    if (code=='m') f |= SDL_WINDOW_MINIMIZED;
    return code=='f' ? f & ~SDL_WINDOW_INPUT_FOCUS : f | SDL_WINDOW_INPUT_FOCUS;
}
static SDL_Window* mouse_focus(void) { return marker()=='l' ? NULL : game_window; }
static bool hide(void) {
    bool ok=SDL_HideCursor();
    if (ok && !SDL_CursorVisible()) fprintf(stderr,"QA cursor hidden\n");
    return ok;
}
static bool show(void) {
    bool ok=SDL_ShowCursor();
    if (ok && SDL_CursorVisible()) fprintf(stderr,"QA cursor restored\n");
    return ok;
}
__attribute__((used,section("__DATA,__interpose")))
static const struct { const void* new_fn; const void* old_fn; } hooks[] = {
    {flags,SDL_GetWindowFlags}, {mouse_focus,SDL_GetMouseFocus},
    {hide,SDL_HideCursor}, {show,SDL_ShowCursor}
};
#endif
