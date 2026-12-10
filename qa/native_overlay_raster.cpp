// Standalone: c++ -std=c++17 $(pkg-config --cflags --libs sdl3) qa/native_overlay_raster.cpp -o /tmp/terra-overlay-qa
#include "../src/desktop/native_overlay_raster.h"
#include "../src/desktop/point_display.h"
#include <array>
#include <cassert>
#include <cstdio>

int main() {
    using terra_native_overlay::Raster;
    constexpr int w=32, h=24;
    std::array<uint32_t,w*h> raw;
    raw.fill(0xff101010);
    std::array<uint8_t,w*h> hud{};
    hud[4*w+4] = 1;
    constexpr SDL_Color rose{255,112,184,255};
    Raster r;
    r.begin(raw.data(),w,h);
    assert(!r.composited() && r.data()==raw.data());
    r.protect(hud.data());
    r.rect(2,3,6,6,rose);
    assert(r.composited() && r.data()!=raw.data());
    assert(r.data()[4*w+3]==0xffff70b8 && r.data()[4*w+4]==raw[4*w+4]);
    assert(raw[4*w+3]==0xff101010);
    r.protect(nullptr);
    r.rect(4,4,5,5,{255,255,255,255}); // Optional FPS paints above the world layer.
    assert(r.data()[4*w+4]==0xffffffff);

    r.begin(raw.data(),w,h);
    // Same geometry as the two triangles from a filled hitbox quad.
    constexpr SDL_FColor fill{1.f,0.f,0.f,.4f};
    r.triangle({1,1},{7,1},{7,7},fill);
    r.triangle({1,1},{7,7},{1,7},fill);
    for(int y=1;y<7;++y) for(int x=1;x<7;++x)
        assert(r.data()[w*y+x]==0xff700a0a); // Uniform alpha across the diagonal.
    assert(r.data()[7*w+6]==raw[7*w+6]);
    r.line({-100,12},{100,12},rose);
    for(int x=0;x<w;++x) assert(r.data()[12*w+x]==0xffff70b8);
    assert(r.data()[11*w+5]==raw[11*w+5]); // Exactly one native pixel.
    r.begin(raw.data(),w,h);
    r.rect(-10,-10,0,0,rose);
    assert(!r.composited() && r.data()==raw.data());

    // Point-class projectiles use one native colored pixel plus an exact
    // one-pixel border; neither the window nor CRT work area enters here.
    constexpr SDL_Color bullet{255,82,151,245};
    r.begin(raw.data(),w,h);
    r.point({w/2.f+.3f,h/2.f+.8f},bullet);
    const auto* image=r.data();
    unsigned core=0, outline=0, extra=0;
    for (int y=0; y<h; ++y) for (int x=0; x<w; ++x) {
        const auto pixel=image[y*w+x];
        if (pixel==0xffff5297) ++core;
        else if (pixel==0xff100c19) ++outline;
        else if (pixel!=raw[y*w+x]) ++extra;
    }
    const int centre=(h/2)*w+w/2;
    assert(image[centre]==0xffff5297 && core==1 && outline==8 && extra==0);
    r.begin(raw.data(),w,h);
    hud.fill(0);
    hud[centre]=1;
    r.protect(hud.data());
    r.point({w/2.f,h/2.f},bullet);
    assert(r.data()[centre]==raw[centre]); // Never paints onto stock HUD.
    r.begin(raw.data(),w,h);
    r.point({-0.001f,0.f},bullet);
    assert(!r.composited());
    r.point({0.f,0.f},bullet);
    assert(r.data()[0]==0xffff5297 && r.data()[1]==0xff100c19 && r.data()[w]==0xff100c19);
    assert(r.data()[w+1]==0xff100c19 && r.data()[2]==raw[2]);

    using namespace terra_point_display;
    static_assert(point_bitmap_edge(LabelKind::bomb,8)==12);
    static_assert(point_bitmap_edge(LabelKind::enemy_base,8)==8 &&
                  point_bitmap_edge(LabelKind::defeat,8)==8);
    static_assert(point_bitmap_edge(LabelKind::bomb,24)==36);
    constexpr auto bright=bomb_ink(0xffffff);
    static_assert(bright.g==1.f && bright.r>.7f && bright.b<.2f);
    static_assert(bomb_ink(0).g==0.f);
    std::puts("PASS native clipping, alpha, exact HUD protection, and bomb-only size/tint");
}
