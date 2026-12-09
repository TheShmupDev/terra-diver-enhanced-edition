// Native dummy-drawable probe for validating work area and manual resize; never packaged.
#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdlib.h>

#if defined(__APPLE__)
static SDL_Window* game_window;
static bool create_window(const char* title, int w, int h, SDL_WindowFlags flags,
                          SDL_Window** window, SDL_Renderer** renderer) {
    fprintf(stderr, "QA create %dx%d flags=%llu\n",w,h,(unsigned long long)flags);
    if (!SDL_CreateWindowAndRenderer(title, w,h,flags,window,renderer)) return false;
    game_window = *window;
    return true;
}
static bool usable(SDL_DisplayID display, SDL_Rect* rect) {
    const char* view = SDL_getenv("TERRA_QA_WINDOW_WORK");
    if (!view) return SDL_GetDisplayUsableBounds(display,rect);
    *rect = (SDL_Rect){0, 0, 0, 0};
    return sscanf(view,"%dx%d",&rect->w,&rect->h)==2;
}
static bool borders(SDL_Window* win, int* top, int* left, int* bottom, int* right) {
    (void)win;
    *top=40; *left=8; *bottom=8; *right=8;
    return true;
}
static float display_scale(SDL_Window* win) {
    const char* dpi = SDL_getenv("TERRA_QA_WINDOW_DPI");
    return dpi ? (float)atof(dpi) : SDL_GetWindowDisplayScale(win);
}
static bool resize_window(SDL_Window* win,int w,int h) {
    fprintf(stderr, "QA request %dx%d\n",w,h);
    return SDL_SetWindowSize(win,w,h);
}
static bool fullscreen(SDL_Window* win,bool mode) {
    fprintf(stderr, "QA fullscreen %d\n",mode);
    return SDL_SetWindowFullscreen(win,mode);
}
static bool fullscreen_mode(SDL_Window* win,const SDL_DisplayMode* mode) {
    fprintf(stderr, "QA exclusive %d\n",mode != NULL);
    return SDL_SetWindowFullscreenMode(win,mode);
}
static bool present(SDL_Renderer* renderer) {
    const char* path=SDL_getenv("TERRA_QA_WINDOW_RESIZE");
    FILE* request=path?fopen(path,"rb"):NULL;
    if (request) {
        int w,h;
        if (fscanf(request,"%dx%d",&w,&h)==2) {
            if (!SDL_SetWindowSize(game_window,w,h)) abort();
            fprintf(stderr,"QA drag %dx%d\n",w,h);
        }
        fclose(request);
        remove(path);
    }
    return SDL_RenderPresent(renderer);
}
__attribute__((used, section("__DATA,__interpose")))
static const struct { const void* replacement; const void* original; } hooks[] = {
    {create_window,SDL_CreateWindowAndRenderer}, {usable,SDL_GetDisplayUsableBounds},
    {borders,SDL_GetWindowBordersSize}, {display_scale,SDL_GetWindowDisplayScale},
    {resize_window,SDL_SetWindowSize}, {fullscreen,SDL_SetWindowFullscreen},
    {fullscreen_mode,SDL_SetWindowFullscreenMode}, {present, SDL_RenderPresent}
};
#endif
