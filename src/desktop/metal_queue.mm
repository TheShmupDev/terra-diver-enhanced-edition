#import <QuartzCore/CAMetalLayer.h>
#include <SDL3/SDL_render.h>

void terra_limit_metal_drawables(SDL_Renderer* renderer) {
    if (auto* layer = (__bridge CAMetalLayer*)SDL_GetRenderMetalLayer(renderer))
        layer.maximumDrawableCount = 2;
}
