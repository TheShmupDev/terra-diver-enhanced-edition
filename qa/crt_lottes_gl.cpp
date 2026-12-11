// Synthetic OpenGL integration fixture. No source game data, visible window,
// or performance measurement. Framebuffer readback is only in this test.
#include "crt_lottes_gl.h"
#include "crt_filters.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <vector>

int main() {
    if (!SDL_Init(SDL_INIT_VIDEO)) { std::printf("init: %s\n",SDL_GetError()); return 1; }
    auto* win=SDL_CreateWindow("Terra CRT private fixture", 800, 600, SDL_WINDOW_HIDDEN);
    if (!win) { std::printf("window: %s\n",SDL_GetError()); return 1; }
    auto* ren=SDL_CreateRenderer(win,"opengl");
    if (!ren) { std::printf("renderer: %s\n",SDL_GetError()); return 1; }
    const auto gl_string=reinterpret_cast<decltype(&glGetString)>(SDL_GL_GetProcAddress("glGetString"));
    std::printf("video=%s renderer=%s hardware=%s\n",SDL_GetCurrentVideoDriver(), SDL_GetRendererName(ren),
                gl_string?reinterpret_cast<const char*>(gl_string(GL_RENDERER)):"unknown");
    crt::OpenGlCrt gl;
    crt::Filter cpu;
    int failures=0;
    const crt::Mode modes[]{crt::Mode::LottesLite,crt::Mode::Lottes,crt::Mode::Royale,crt::Mode::LottesLite,
                            crt::Mode::Royale,crt::Mode::Lottes,crt::Mode::Royale,crt::Mode::Pvm,crt::Mode::LottesLite,
                            crt::Mode::Pvm,crt::Mode::Lottes,crt::Mode::Pvm,crt::Mode::Royale};
    for (int group=0;group<int(std::size(modes));++group) {
        const auto mode=modes[group];
        const bool lite=mode==crt::Mode::LottesLite, royale=mode==crt::Mode::Royale;
        const char* name=mode==crt::Mode::Pvm?"PVM":royale?"Royale":lite?"Lite":"Full";
        size_t prior_sum=0;
        for (int i=0;i<9;++i) {
            const int box=i/3, generation=i%3, pattern=generation?5:2;
            const int w=box==0?90:box==1?79:(group==6||mode==crt::Mode::Pvm)?629:48;
            const int h=box==0?72:box==1?58:(group==6||mode==crt::Mode::Pvm)?473:18;
            const int x=box==0?4:7, y=box==1?9:6;
            const int sw=(w>90)?352:12, sh=(w>90)?224:9;
            std::vector<Uint32> src(size_t(sw)*sh);
            for (int v=0;v<sh;++v) for (int u=0;u<sw;++u) {
                const unsigned r=(u*17+v*11+pattern*(v+13))&255;
                const unsigned g=(u*31+v*19+pattern*(u+31))&255;
                const unsigned b=(u*101+v*71+pattern*41)&255;
                src[v*sw+u]=(r<<16)|(g<<8)|b;
            }
            SDL_SetRenderDrawColor(ren,13,37,67,255); SDL_RenderClear(ren);
            if (!gl.draw(ren,src.data(),sw,sh,w,h,x,{float(x),float(y),float(w),float(h)},generation!=2,mode,y)) {
                std::printf("gl draw failed: %s (%s %dx%d)\n",SDL_GetError(),name,w,h); return 1;
            }
            SDL_SetRenderDrawColor(ren,57,93,171,255);
            SDL_FRect ui{0,0,3,3}; SDL_RenderFillRect(ren,&ui);
            auto* rb=SDL_RenderReadPixels(ren,nullptr);
            if (!rb) { std::printf("read: %s\n",SDL_GetError()); return 1; }
            std::vector<Uint32> ref(size_t(w)*h);
            cpu.render(mode,src.data(),sw,sh,ref.data(),w,h,w,false,x,y);
            int max=0,n=0;
            size_t sum=0;
            for (int py=0;py<h;++py) for (int px=0;px<w;++px) {
                Uint8 r,g,b,a; SDL_ReadSurfacePixel(rb,x+px,y+py,&r,&g,&b,&a);
                sum+=r+g+b;
                const auto z=ref[py*w+px];
                const int d=std::max({std::abs(int(r)-int(z>>16&255)),std::abs(int(g)-int(z>>8&255)),std::abs(int(b)-int(z&255))});
                max=std::max(max,d); n+=d>4;
            }
            Uint8 r,g,b,a; SDL_ReadSurfacePixel(rb,1,1,&r,&g,&b,&a);
            const bool ui_pass=r==57&&g==93&&b==171;
            SDL_ReadSurfacePixel(rb,0,10,&r,&g,&b,&a);
            const bool bg_pass=r==13&&g==37&&b==67;
            const bool fresh_pass=sum>0 && (generation==0 || (generation==1 ? sum!=prior_sum : sum==prior_sum));
            std::printf("group=%d %s %dx%d frame=%d max_delta=%d beyond4=%d UI=%d clear=%d fresh=%d\n",
                        group,name,w,h,generation,max,n,ui_pass,bg_pass,fresh_pass);
            failures+=n || !ui_pass || !bg_pass || !fresh_pass;
            prior_sum=sum;
            SDL_DestroySurface(rb);
            SDL_RenderPresent(ren);
        }
    }
    gl.close();
    SDL_DestroyRenderer(ren); SDL_DestroyWindow(win); SDL_Quit();
    return failures?1:0;
}
