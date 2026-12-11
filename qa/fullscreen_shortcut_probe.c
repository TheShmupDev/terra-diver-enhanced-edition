// Offscreen native video/input observation, optionally modeling exclusive scanout.
#include <SDL3/SDL.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#ifdef __APPLE__
extern Uint64 fields(void) __asm("__Z11sat_vblanksv");
static bool poll(SDL_Event* e) {
    static int pipe=-1;
    if (pipe<0) pipe=open(SDL_getenv("TERRA_ALT_ENTER_FIFO"),O_RDONLY|O_NONBLOCK);
    unsigned char msg[3];
    if (pipe>=0 && read(pipe,msg,3)==3) {
        SDL_zero(*e);
        e->key.type=msg[0] == 'u' ? SDL_EVENT_KEY_UP : SDL_EVENT_KEY_DOWN;
        e->key.scancode=(SDL_Scancode)msg[1];
        e->key.mod=msg[2] ? SDL_KMOD_LALT : SDL_KMOD_NONE;
        e->key.repeat=msg[0] == 'r';
        return true;
    }
    return SDL_PollEvent(e);
}
static bool allow_exclusive(void) { return SDL_getenv("TERRA_QA_EXCLUSIVE") != NULL; }
static bool exclusive;
static SDL_DisplayMode exclusive_mode;
static bool closest(SDL_DisplayID display, int w, int h, float rate, bool hidpi, SDL_DisplayMode* out) {
    if (!allow_exclusive()) return SDL_GetClosestFullscreenDisplayMode(display,w,h,rate,hidpi,out);
    if (w <= 0 || h <= 0) return false;
    *out=(SDL_DisplayMode){.displayID=display,.w=w,.h=h,.refresh_rate=rate,.pixel_density=1.f};
    return true;
}
static bool set_mode(SDL_Window* window, const SDL_DisplayMode* mode) {
    if (!allow_exclusive()) return SDL_SetWindowFullscreenMode(window,mode);
    exclusive=mode!=NULL;
    if (mode) exclusive_mode=*mode;
    // Dummy cannot switch scanout. Keep real SDL fullscreen/resize behavior,
    // but model acknowledgement of an available exclusive display mode.
    return SDL_SetWindowFullscreenMode(window,NULL);
}
static const SDL_DisplayMode* get_mode(SDL_Window* window) {
    if (!allow_exclusive()) return SDL_GetWindowFullscreenMode(window);
    return exclusive ? &exclusive_mode : NULL;
}
static int display_mode(SDL_Window* window) {
    return !(SDL_GetWindowFlags(window)&SDL_WINDOW_FULLSCREEN) ? 0 : get_mode(window) ? 2 : 1;
}
static bool bring_forward(SDL_Window* window) {
    fprintf(stderr,"QA foreground %d\n",display_mode(window));
    return SDL_RaiseWindow(window);
}
static bool present(SDL_Renderer* renderer) {
    SDL_Window* window=SDL_GetRenderWindow(renderer);
    int w,h;
    SDL_GetWindowSize(window,&w,&h);
    const int mode=display_mode(window);
    static int old_mode=-1,old_w,old_h;
    if (mode!=old_mode || w!=old_w || h!=old_h) {
        fprintf(stderr,"QA display %d %dx%d field=%llu\n",mode,w,h,(unsigned long long)fields());
        old_mode=mode;old_w=w;old_h=h;
    }
    return SDL_RenderPresent(renderer);
}
__attribute__((used,section("__DATA,__interpose")))
static const struct {const void* f;const void* orig;} hooks[]={
    {poll,SDL_PollEvent},{present,SDL_RenderPresent},{bring_forward,SDL_RaiseWindow},
    {closest,SDL_GetClosestFullscreenDisplayMode},{set_mode,SDL_SetWindowFullscreenMode},
    {get_mode,SDL_GetWindowFullscreenMode}
};
#endif
