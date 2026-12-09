// Used only by the isolated native Mac smoke tests.
#include <SDL3/SDL.h>
#include <math.h>
#include <stdio.h>
#ifdef __APPLE__
static unsigned presented;
static unsigned shown;
static bool geometry(SDL_Renderer* renderer, SDL_Texture* texture,
    const SDL_Vertex* vertices, int count, const int* indices, int size) {
    SDL_Rect clip = {0};
    const char* path = SDL_getenv("TERRA_QA_POINT_GEOMETRY");
    // Point Display submits flat quads with the game picture as its clip.
    if (path && !texture && count >= 4 && count % 4 == 0 && size == count / 4 * 6 &&
        SDL_RenderClipEnabled(renderer) && SDL_GetRenderClipRect(renderer,&clip) && clip.w > 100 && clip.h > 100) {
        float x0 = vertices[0].position.x, y0 = vertices[0].position.y, x1 = x0, y1 = y0;
        for(int i=1;i<count;++i) {
            x0=fminf(x0,vertices[i].position.x); x1=fmaxf(x1,vertices[i].position.x);
            y0=fminf(y0,vertices[i].position.y); y1=fmaxf(y1,vertices[i].position.y);
        }
        FILE* f = fopen(path,"a");
        if (f) {
            fprintf(f,"%u %d %.1f %.1f %.1f %.1f\n",presented,count,x0,y0,x1,y1);
            fclose(f);
        }
        if (x0 >= clip.x && x1 <= clip.x+clip.w && y0 >= clip.y+12 && y1 <= clip.y+clip.h) ++shown;
    }
    return SDL_RenderGeometry(renderer,texture,vertices,count,indices,size);
}
static bool present(SDL_Renderer* renderer) {
    const char* path = SDL_getenv("TERRA_QA_POINT_SCREENSHOT");
    if (shown && path && shown == 2) {
        SDL_Surface* surf=SDL_RenderReadPixels(renderer,NULL);
        if (surf) { SDL_SaveBMP(surf,path); SDL_DestroySurface(surf); }
        ++shown;
    }
    ++presented;
    return SDL_RenderPresent(renderer);
}
__attribute__((used, section("__DATA,__interpose")))
static const struct { const void* replacement; const void* original; } hooks[] = {
    {geometry, SDL_RenderGeometry}, {present, SDL_RenderPresent}
};
#endif
