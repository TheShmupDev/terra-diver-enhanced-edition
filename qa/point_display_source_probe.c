// Isolated macOS smoke test, with CRT and all non-point overlays disabled.
// VDP2 emits RGB into XRGB8888 with unused high byte 0; the native overlay
// raster marks its composited pixels with 0xff. No guest buffer is read here.
#include <SDL3/SDL.h>
#include <stdio.h>
#ifdef __APPLE__
static unsigned presented, shown;
static bool update(SDL_Texture* texture, const SDL_Rect* region, const void* pixels, int pitch) {
    const char* path = SDL_getenv("TERRA_QA_POINT_SOURCE");
    if (path && !region && texture && texture->format == SDL_PIXELFORMAT_XRGB8888 &&
        texture->w >= 320 && texture->w <= 704 && texture->h >= 192 && texture->h <= 512 &&
        pitch >= texture->w * 4 && pixels) {
        int x0=texture->w, x1=0, y0=texture->h, y1=0, count=0;
        for(int y=0;y<texture->h;++y) {
            const Uint32* row=(const Uint32*)((const char*)pixels+y*pitch);
            for(int x=0;x<texture->w;++x) if(row[x]>>24) {
                ++count;
                if (x < x0) x0=x;
                if (x > x1) x1=x;
                if (y < y0) y0=y;
                if (y > y1) y1=y;
            }
        }
        if (count) {
            FILE* f = fopen(path,"a");
            if (f) { fprintf(f,"%u %d %d %d %d %d\n",presented,count,x0,y0,x1,y1); fclose(f); }
            ++shown;
        }
    }
    return SDL_UpdateTexture(texture,region,pixels,pitch);
}
static bool present(SDL_Renderer* renderer) {
    const char* path = SDL_getenv("TERRA_QA_POINT_SCREENSHOT");
    if (shown == 2 && path) {
        SDL_Surface* surf=SDL_RenderReadPixels(renderer,NULL);
        if (surf) { SDL_SaveBMP(surf,path); SDL_DestroySurface(surf); }
        ++shown;
    }
    ++presented;
    return SDL_RenderPresent(renderer);
}
__attribute__((used, section("__DATA,__interpose")))
static const struct { const void* replacement; const void* original; } hooks[] = {
    {update, SDL_UpdateTexture}, {present, SDL_RenderPresent}
};
#endif
