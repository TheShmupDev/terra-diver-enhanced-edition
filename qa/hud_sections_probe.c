// Isolated macOS dummy-drawable texture probe. This is not linked into the game.
#include <SDL3/SDL.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>

#ifdef __APPLE__
static bool create_window(const char* title, int w, int h, SDL_WindowFlags flags,
                          SDL_Window** window, SDL_Renderer** renderer) {
    const char* size = SDL_getenv("TERRA_QA_HUD_SIZE");
    if (size && sscanf(size, "%dx%d", &w, &h) != 2) abort();
    return SDL_CreateWindowAndRenderer(title, w, h, flags, window, renderer);
}
static bool present(SDL_Renderer* renderer) {
    const char* request_path = SDL_getenv("TERRA_QA_HUD_CAPTURE");
    FILE* request = request_path ? fopen(request_path, "r") : NULL;
    if (request) {
        char path[2048];
        const bool valid = fgets(path, sizeof path, request) != NULL;
        fclose(request);
        remove(request_path);
        if (valid) {
            SDL_Surface* surface = SDL_RenderReadPixels(renderer, NULL);
            if (!surface || !SDL_SaveBMP(surface, path)) abort();
            SDL_DestroySurface(surface);
        }
    }
    return SDL_RenderPresent(renderer);
}
__attribute__((used, section("__DATA,__interpose")))
static const struct { const void* replacement; const void* original; } hooks[] = {
    {create_window, SDL_CreateWindowAndRenderer}, {present, SDL_RenderPresent}
};
#endif
