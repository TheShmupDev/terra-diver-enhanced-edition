// QA-only offscreen drawable and presentation instrumentation.
#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#if defined(__APPLE__)
static bool create_window(const char* title, int w, int h, SDL_WindowFlags flags,
                          SDL_Window** window, SDL_Renderer** renderer) {
    const char* fixture = SDL_getenv("TERRA_QA_OUTPUT_SIZE");
    if (fixture && sscanf(fixture, "%dx%d", &w, &h) != 2) abort();
    if (!SDL_CreateWindowAndRenderer(title, w, h, flags, window, renderer)) return false;
    SDL_GetCurrentRenderOutputSize(*renderer, &w, &h);
    fprintf(stderr, "QA drawable %dx%d\n", w, h);
    return true;
}
static SDL_Texture* create_texture(SDL_Renderer* renderer, SDL_PixelFormat format,
                                   SDL_TextureAccess access, int w, int h) {
    if (format == SDL_PIXELFORMAT_XRGB8888 && access == SDL_TEXTUREACCESS_STREAMING && w >= 1000)
        fprintf(stderr, "QA CRT texture %dx%d\n", w, h);
    return SDL_CreateTexture(renderer, format, access, w, h);
}
static bool fullscreen(SDL_Window* window, bool mode) {
    fprintf(stderr, "QA desktop fullscreen change\n");
    return SDL_SetWindowFullscreen(window, mode);
}
static bool fullscreen_mode(SDL_Window* window, const SDL_DisplayMode* mode) {
    fprintf(stderr, "QA desktop display mode change\n");
    return SDL_SetWindowFullscreenMode(window, mode);
}
__attribute__((used, section("__DATA,__interpose")))
static const struct { const void* replacement; const void* original; } hooks[] = {
    {create_window, SDL_CreateWindowAndRenderer}, {create_texture, SDL_CreateTexture},
    {fullscreen, SDL_SetWindowFullscreen}, {fullscreen_mode, SDL_SetWindowFullscreenMode}
};
#endif
