// QA timestamps for the last desktop pad sample and the following SDL presentation.
#define _GNU_SOURCE
#include <SDL3/SDL.h>
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>

static Uint64 sampled;

#ifdef __APPLE__
static const bool *timed_keyboard(int *count) {
    const bool *keys = SDL_GetKeyboardState(count);
#else
const bool *SDL_GetKeyboardState(int *count) {
    static const bool *(*keyboard)(int *);
    if (!keyboard) keyboard = dlsym(RTLD_NEXT, "SDL_GetKeyboardState");
    const bool *keys = keyboard(count);
#endif
    sampled = SDL_GetTicksNS();
    return keys;
}

#ifdef __APPLE__
static bool timed_present(SDL_Renderer *renderer) {
    bool shown = SDL_RenderPresent(renderer);
#else
bool SDL_RenderPresent(SDL_Renderer *renderer) {
    static bool (*present)(SDL_Renderer *);
    if (!present) present = dlsym(RTLD_NEXT, "SDL_RenderPresent");
    bool shown = present(renderer);
#endif
    Uint64 now = SDL_GetTicksNS();
    static FILE *trace;
    if (!trace) {
        trace = fopen(getenv("TERRA_FRAME_TRACE"), "w");
        if (!trace) abort();
        // The game exits with _Exit after the final field.
        setvbuf(trace, NULL, _IOLBF, 0);
    }
    if (shown) fprintf(trace, "%llu %llu\n", (unsigned long long)now, (unsigned long long)sampled);
    sampled = 0;
    return shown;
}

#ifdef __APPLE__
__attribute__((used, section("__DATA,__interpose")))
static const struct { const void *probe, *original; } hooks[] = {
    {timed_keyboard, SDL_GetKeyboardState}, {timed_present, SDL_RenderPresent}
};
#endif
