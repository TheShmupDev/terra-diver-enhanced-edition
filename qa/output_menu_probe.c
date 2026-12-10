// QA-only offscreen drawable and presentation instrumentation.
#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#if defined(__APPLE__)
static bool output_size(SDL_Renderer* renderer, int* w, int* h) {
    const char* fixture = SDL_getenv("TERRA_QA_OUTPUT_SIZE");
    // SDL dummy switches to its fixed desktop when entering fullscreen. Report
    // the controlled test drawable across all modes, without faking mode flags.
    if (fixture) return sscanf(fixture, "%dx%d", w, h) == 2;
    return SDL_GetCurrentRenderOutputSize(renderer, w, h);
}
static bool create_window(const char* title, int w, int h, SDL_WindowFlags flags,
                          SDL_Window** window, SDL_Renderer** renderer) {
    const char* fixture = SDL_getenv("TERRA_QA_OUTPUT_SIZE");
    if (fixture && sscanf(fixture, "%dx%d", &w, &h) != 2) abort();
    if (!SDL_CreateWindowAndRenderer(title, w, h, flags, window, renderer)) return false;
    output_size(*renderer, &w, &h);
    fprintf(stderr, "QA drawable %dx%d\n", w, h);
    return true;
}
static SDL_Texture* create_texture(SDL_Renderer* renderer, SDL_PixelFormat format,
                                   SDL_TextureAccess access, int w, int h) {
    if (format == SDL_PIXELFORMAT_XRGB8888 && access == SDL_TEXTUREACCESS_STREAMING)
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
static SDL_DisplayMode** display_modes(SDL_DisplayID display, int* count) {
    const char* marker = SDL_getenv("TERRA_QA_DISPLAY_MODES");
    if (!marker) return SDL_GetFullscreenDisplayModes(display, count);
    int limited = 0;
    FILE* unavailable = fopen(marker, "rb");
    if (unavailable) {
        limited = fgetc(unavailable);
        fclose(unavailable);
    }
    static SDL_DisplayMode modes[] = {
        {.w = 1920, .h = 1080, .refresh_rate = 144}, {.w = 320, .h = 240},
        {.w = 3840, .h = 2160}, {.w = 1600, .h = 1200}, {.w = 640, .h = 480},
        {.w = 1920, .h = 1080, .refresh_rate = 60}, {.w = 400, .h = 300},
        {.w = 3440, .h = 1440}, {.w = 2560, .h = 1440}, {.w = 1920, .h = 1440},
        {.w = 1280, .h = 1024}, {.w = 1280, .h = 720}, {.w = 1024, .h = 768},
        {.w = 800, .h = 600}, {.w = 512, .h = 384}, {.w = 640, .h = 480, .refresh_rate = 70},
        {.w = 0, .h = 240}
    };
    const int n = limited == '0' ? 0 : limited == '1' ? 1 : sizeof(modes)/sizeof(*modes);
    if (count) *count = n;
    SDL_DisplayMode** result = SDL_malloc(sizeof(*result) * (n + 1));
    if (!result) abort();
    for (int i = 0; i < n; ++i)
        result[i] = limited == '1' ? modes + 4 : modes + i;
    result[n] = NULL;
    return result;
}
__attribute__((used, section("__DATA,__interpose")))
static const struct { const void* replacement; const void* original; } hooks[] = {
    {create_window, SDL_CreateWindowAndRenderer}, {output_size, SDL_GetCurrentRenderOutputSize}, {create_texture, SDL_CreateTexture},
    {display_modes, SDL_GetFullscreenDisplayModes}, {fullscreen, SDL_SetWindowFullscreen}, {fullscreen_mode, SDL_SetWindowFullscreenMode}
};
#endif
