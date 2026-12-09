#include "crt_lottes_gl.h"
#include "crt_filters.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <vector>
int main() {
    if (!SDL_Init(SDL_INIT_VIDEO)) { std::printf("init: %s\n",SDL_GetError()); return 1; }
    auto* win=SDL_CreateWindow("Terra CRT private fixture", 112, 96, SDL_WINDOW_HIDDEN);
    if (!win) { std::printf("window: %s\n",SDL_GetError()); return 1; }
    auto* ren=SDL_CreateRenderer(win,"opengl");
    if (!ren) { std::printf("renderer: %s\n",SDL_GetError()); return 1; }
    std::printf("video=%s renderer=%s\n",SDL_GetCurrentVideoDriver(), SDL_GetRendererName(ren));
    constexpr int sw=12, sh=9;
    std::array<Uint32,sw*sh> src{};
    for (int y=0;y<sh;y++) for (int x=0;x<sw;x++)
        src[y*sw+x]=(Uint32((x*17+y*11)&255)<<16)|(Uint32((x*31+y*19)&255)<<8)|Uint32((x*101+y*71)&255);
    crt::LottesGL gl;
    crt::Filter cpu;
    int failures = 0;
    for (int i=0;i<12;i++) {
        const int k = i % 6;
        const bool lite = i < 6;
        const int w=k<2?90:k<4?79:48,h=k<2?72:k<4?58:18,x=k<2?4:7,y=6;
        SDL_SetRenderDrawColor(ren,13,37,67,255); SDL_RenderClear(ren);
        if (!gl.draw(ren,src.data(),sw,sh,w,h,x,{float(x),float(y),float(w),float(h)},k%2 == 0,lite)) {
            std::printf("gl draw failed: %s\n",SDL_GetError()); return 1;
        }
        SDL_SetRenderDrawColor(ren,57,93,171,255);
        SDL_FRect ui{0,0,3,3}; SDL_RenderFillRect(ren,&ui);
        auto* rb=SDL_RenderReadPixels(ren,nullptr);
        if (!rb) { std::printf("read: %s\n",SDL_GetError()); return 1; }
        std::vector<Uint32> ref(w*h);
        cpu.render(lite ? crt::Mode::LottesLite : crt::Mode::Lottes,src.data(),sw,sh,ref.data(),w,h,w,false,x,y);
        int max=0,n=0;
        for(int py=0;py<h;py++) for(int px=0;px<w;px++) {
            Uint8 r,g,b,a; SDL_ReadSurfacePixel(rb,x+px,y+py,&r,&g,&b,&a);
            const auto z=ref[py*w+px];
            const int d=std::max({std::abs(int(r)-int(z>>16&255)),std::abs(int(g)-int(z>>8&255)),std::abs(int(b)-int(z&255))});
            max=std::max(max,d); n += d>4;
        }
        Uint8 r,g,b,a; SDL_ReadSurfacePixel(rb,1,1,&r,&g,&b,&a);
        const bool ui_pass=r==57&&g==93&&b==171;
        SDL_ReadSurfacePixel(rb,0,10,&r,&g,&b,&a);
        const bool bg_pass=r==13&&g==37&&b==67;
        std::printf("pass=%d %s %dx%d max_delta=%d beyond4=%d UI=%d clear=%d\n",i,lite?"Lite":"Full",w,h,max,n,ui_pass,bg_pass);
        failures += n || !ui_pass || !bg_pass;
        SDL_DestroySurface(rb);
        SDL_RenderPresent(ren);
    }
    gl.close();
    SDL_DestroyRenderer(ren); SDL_DestroyWindow(win); SDL_Quit();
    return failures ? 1 : 0;
}
