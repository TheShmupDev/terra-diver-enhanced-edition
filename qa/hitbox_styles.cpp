// Offscreen SDL software smoke/benchmark. Run for Saturn and with -DTERRA_STV.
// c++ -O3 -std=c++20 -Isrc -Isrc/desktop -I<VENDOR/runtime/include>
//     $(pkg-config --cflags sdl3) qa/hitbox_styles.cpp $(pkg-config --libs sdl3) -o /tmp/qa-hitboxes
#include <SDL3/SDL.h>
#include <algorithm>
#include <cassert>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <cstring>
#include <string_view>
#include <vector>
#include "collision_overlay.h"

uint8_t g_wram_h[1 << 20], g_wram_l[1 << 20];
uint32_t g_sh2_watch_lo, g_sh2_watch_len;
void sh2_watch_store(uint32_t, uint32_t, int) { assert(false); }
uint32_t sh2_io_read(uint32_t, int) { assert(false); return 0; }
static SDL_Renderer* g_ren;
static bool terra_preview_sprites = true;
static int g_tex_w = 352, g_tex_h = 224;
static struct { std::string_view value; std::string_view get(const char*, const char*) { return value; } } g_settings;
static unsigned lines, draws;
static bool record_line(SDL_Renderer* renderer, float x, float y, float xx, float yy) {
    ++lines;
    return SDL_RenderLine(renderer, x, y, xx, yy);
}
static bool record_geometry(SDL_Renderer* renderer, SDL_Texture* texture, const SDL_Vertex* v,
                            int count, const int* indices, int num_indices) {
    ++draws;
    return SDL_RenderGeometry(renderer, texture, v, count, indices, num_indices);
}
#define SDL_RenderLine record_line
#define SDL_RenderGeometry record_geometry
#include "collision_overlay.inc"
#undef SDL_RenderGeometry
#undef SDL_RenderLine

using namespace terra_collision;
using terra_hitboxes::Style;
static Vec world(int x, int y, int z) { return {x * unit, y * unit, z * unit}; }
static void prime() {
    st16(collision_layout.scene, 0x0602);
    st32(collision_layout.tick, 7);
    for (int i = 0; i < 3; ++i)
        st32(collision_layout.camera + 4*i, i == 2 ? uint32_t(256*unit) : 0);
    enabled = true;
    active_queries().tick = 7;
}

static std::vector<uint32_t> snapshot(SDL_Surface* s) {
    SDL_RenderPresent(g_ren);
    std::vector<uint32_t> result(size_t(s->w)*s->h);
    for (int y = 0; y < s->h; ++y)
        std::memcpy(result.data() + size_t(y)*s->w, static_cast<const uint8_t*>(s->pixels) + size_t(y)*s->pitch,
                    size_t(s->w)*sizeof(uint32_t));
    return result;
}

static void clear() {
    SDL_SetRenderClipRect(g_ren, nullptr);
    SDL_SetRenderDrawColor(g_ren, 19, 29, 43, 255);
    assert(SDL_RenderClear(g_ren));
    assert(SDL_SetRenderDrawBlendMode(g_ren, SDL_BLENDMODE_BLEND));
}

static void verify(int height, const char* output) {
    const int width = height * 16 / 9, vp_width = height * 4 / 3;
    const int origin = (width - vp_width) / 2;
    SDL_FRect vp{float(origin), 0, float(vp_width), float(height)};
    SDL_Surface* s = SDL_CreateSurface(width, height, SDL_PIXELFORMAT_RGBA32);
    assert(s && (g_ren = SDL_CreateSoftwareRenderer(s)));
    clear();
    const auto background = snapshot(s);
    auto& queries = active_queries();
    const Shape box_shape = box(world(-36,-32,0), world(36,32,0), Role::Player, 1);
    const Shape sphere_shape = sphere(world(82,24,4), 24 * unit, Role::PlayerShot, 2);
    // Partly outside 4:3, so filled triangles must be clipped, too.
    const Shape edge_shape = box(world(-195,50,1),world(-150,74,1),Role::Enemy,3);
    const Shape point_shape = sphere(world(-90,-61,1), 0, Role::EnemyShot, 4);
    queries.shapes[0]=box_shape; queries.shapes[1]=sphere_shape;
    queries.shapes[2]=edge_shape; queries.shapes[3]=point_shape; queries.count=4;
    auto draw = [&](std::string_view name, const char* label) {
        clear();
        lines=draws=0;
        g_settings.value=name;
        draw_collision_overlay(vp);
        const auto im=snapshot(s);
        if (output && label) {
            const auto path = std::string(output)+"-"+std::to_string(height)+"-"+label+".bmp";
            assert(SDL_SaveBMP(s,path.c_str()));
        }
        for (int y=0;y<height;++y) {
            const auto row=im.begin()+size_t(y)*width, before=background.begin()+size_t(y)*width;
            assert(std::equal(row,row+origin,before));
            assert(std::equal(row+origin+vp_width,row+width,before+origin+vp_width));
        }
        return im;
    };
    // An observed live collectible must actually reach the post-CRT painter
    // (not turn the green player hurtbox into a larger pickup radius).
    constexpr uint32_t item = 0x06075000;
    const auto count = queries.count;
    queries.count = 0;
    st8(item, 0x0b); st8(item+2,1);
    st32(item+0x34,0); st32(item+0x38,0); st32(item+0x3c,0);
    capture_pickup(item,12*unit,ld32(collision_layout.tick));
    for (auto mode : {"wireframe","thick-outline","filled"}) {
        const auto picture=draw(mode,nullptr);
        bool violet=false;
        for (size_t i=0; i<picture.size() && !violet; ++i) {
            if (picture[i]==background[i]) continue;
            uint8_t r,g,b,a;
            SDL_GetRGBA(picture[i],SDL_GetPixelFormatDetails(s->format),nullptr,&r,&g,&b,&a);
            violet=b>r && r>g;
        }
        assert(violet);
        st8(item+2,2); // pickup already collected during this update
        assert(draw(mode,nullptr)==background);
        st8(item+2,1);
    }
    st8(item,0); pickups.count=0; queries.count=count;
    const auto wire = draw("", "wireframe");
    assert(wire != background && lines == 96 && draws == 1);
    assert(draw("wireframe",nullptr) == wire); // Explicit/default modes, exact pixels.
    const auto thick = draw("thick-outline", "thick");
    assert(thick != wire && lines == 0 && draws == 1);
    const auto fill = draw("filled", "filled");
    assert(fill != thick && lines == 0 && draws == 1);
    const size_t middle=size_t(height/2)*width+width/2;
    assert(wire[middle] == background[middle] && thick[middle] == background[middle]);
    assert(fill[middle] != background[middle] && fill[middle+1] == fill[middle]); // single-opacity interior.
    auto duplicate = sphere_shape;
    duplicate.owner = 100;
    queries.shapes[4]=duplicate; queries.count=5;
    assert(draw("filled", nullptr) == fill);
    assert(draw("thick-outline", nullptr) == thick);
    const float sx=vp.w/g_tex_w, sy=vp.h/g_tex_h;
    const int sample_x=width/2+int(15*sx), mid_y=height/2-int(32*sy);
    auto thickness = [&](const auto& im) {
        unsigned n=0;
        for (int y=mid_y-9;y<=mid_y+9;++y) {
            const size_t index=size_t(y)*width+sample_x;
            n+=im[index]!=background[index];
        }
        return n;
    };
    const auto w1=thickness(wire), w2=thickness(thick);
    assert(w2>w1 && w2>=2 && w2<=8);
    std::printf("%d: wire %u px, thick %u px; one geometry draw for each new style\n",height,w1,w2);

    // Dense case: 160 small spheres, 80 boxes and 80 points, recorded again
    // from an independent owner as can happen in the collision-query table.
    for (unsigned i=0;i<320;++i) {
        const auto p=world(int(i%20)*16-152,int(i/20)*13-100,0);
        const auto role=Role(i%4);
        if (i<160) queries.shapes[i]=sphere(p,4*unit,role,i);
        else if (i<240) queries.shapes[i]=box(p,offset(p,world(6,4,7)),role,i);
        else queries.shapes[i]=sphere(p,0,role,i);
        queries.shapes[i+320]=queries.shapes[i]; queries.shapes[i+320].owner=i+1000;
    }
    queries.count=640;
    for (auto mode : {"wireframe", "thick-outline", "filled"}) {
        g_settings.value=mode;
        std::vector<double> timed;
        for (int run=0;run<31;++run) {
            clear(); lines=draws=0;
            const auto a=std::chrono::steady_clock::now();
            draw_collision_overlay(vp); SDL_RenderPresent(g_ren);
            const auto b=std::chrono::steady_clock::now();
            if (run>3) timed.push_back(std::chrono::duration<double,std::milli>(b-a).count());
        }
        std::sort(timed.begin(),timed.end());
        std::printf("%d %-13s median %.3f ms p95 %.3f ms, %u lines + %u geometry calls\n",
                    height,mode,timed[timed.size()/2],timed[timed.size()*95/100],lines,draws);
    }
    SDL_DestroyRenderer(g_ren);
    SDL_DestroySurface(s);
}
static void verify_point_contrast(int height, const char* output) {
    const int width = height * 16 / 9, picture_width = height * 4 / 3;
    const int left = (width - picture_width) / 2;
    const SDL_FRect picture{float(left), 0.f, float(picture_width), float(height)};
    auto* surface = SDL_CreateSurface(width, height, SDL_PIXELFORMAT_RGBA32);
    assert(surface && (g_ren = SDL_CreateSoftwareRenderer(surface)));
    auto& queries = active_queries();
    queries.count = 6;
    queries.shapes[0] = sphere(world(-55,-40,0), 0, Role::PlayerShot, 1);
    queries.shapes[1] = sphere(world(55,-40,0), 0, Role::EnemyShot, 2);
    queries.shapes[2] = sphere(world(-55,40,0), 0, Role::PlayerShot, 3);
    queries.shapes[3] = sphere(world(55,40,0), 0, Role::EnemyShot, 4);
    // Left marker straddles the game edge; near-plane point must not draw.
    queries.shapes[4] = sphere(world(-176,10,0), 0, Role::EnemyShot, 5);
    queries.shapes[5] = sphere(world(0,0,240), 0, Role::EnemyShot, 6);
    const terra_hitboxes::Projection projection{{0,0,256*unit}, picture,
        picture.w/g_tex_w, picture.h/g_tex_h};
    const auto* format = SDL_GetPixelFormatDetails(surface->format);
    const auto dark = SDL_MapRGBA(format,nullptr,19,29,43,255);
    const auto light = SDL_MapRGBA(format,nullptr,239,235,219,255);
    const auto outline = SDL_MapRGBA(format,nullptr,16,12,25,255);
    const auto highlight = SDL_MapRGBA(format,nullptr,255,247,230,255);
    const auto locator = terra_hitboxes::point_locator(picture.h);
    const std::vector<uint8_t> guest_before(std::begin(g_wram_h), std::end(g_wram_h));
    std::vector<uint32_t> previous;
    for (auto mode : {"wireframe","thick-outline","filled"}) {
        clear();
        SDL_SetRenderDrawColor(g_ren,239,235,219,255);
        const SDL_FRect half{0,float(height/2), float(width),float(height-height/2)};
        assert(SDL_RenderFillRect(g_ren,&half));
        g_settings.value=mode;
        lines=draws=0;
        draw_collision_overlay(picture);
        const auto frame=snapshot(surface);
        assert(lines==0 && draws==1);
        assert(std::equal(guest_before.begin(), guest_before.end(), std::begin(g_wram_h)));
        if (!previous.empty()) assert(frame == previous);
        previous=frame;
        if (output && std::string_view(mode)=="wireframe") {
            const auto path=std::string(output)+"-"+std::to_string(height)+"-contrast.bmp";
            assert(SDL_SaveBMP(surface,path.c_str()));
        }
        const auto center = frame[size_t(height/2)*width+width/2];
        assert(center==light);
        for (unsigned i=0; i<4; ++i) {
            const auto point=projection.screen(queries.shapes[i].low);
            const int x=int(std::floor(point.x)), y=int(std::floor(point.y));
            const auto rgb=terra_hitboxes::colors[unsigned(queries.shapes[i].role)];
            const auto core=SDL_MapRGBA(format,nullptr,rgb.r,rgb.g,rgb.b,255);
            assert(frame[size_t(y)*width+x] == core); // the projected collision center stays put.
            const auto background=i<2 ? dark : light;
            const float reach=(locator.inner + locator.outer)/2;
            auto pixel = [&](float xx, float yy) { return frame[size_t(std::floor(yy))*width+size_t(std::floor(xx))]; };
            for (float side : {-1.f,1.f}) {
                bool dark_tick=false, bright_tick=false;
                for (int radial=-2;radial<=2;++radial) for (int cross=-1;cross<=1;++cross) {
                    dark_tick |= pixel(point.x+side*(reach+radial),point.y+cross)==outline;
                    bright_tick |= pixel(point.x+cross,point.y+side*(reach+radial))==highlight;
                }
                assert(dark_tick && bright_tick);
            }
            assert(pixel(point.x+reach,point.y+reach)==background); // no closed contour.
            const float gap=(terra_hitboxes::point_core(picture.h)+terra_hitboxes::point_outline(picture.h)+locator.inner)/2;
            assert(pixel(point.x+gap,point.y)==background);
            assert(pixel(point.x,point.y-gap)==background);
        }
        for (int y=0; y<height; ++y) {
            const auto bg=y<height/2 ? dark : light;
            assert(frame[size_t(y)*width+left-1] == bg);
            assert(frame[size_t(y)*width+left+picture_width] == bg);
        }
    }
    std::printf("%d: role colors and outline visible over dark/light, three styles, one draw\n",height);
    SDL_DestroyRenderer(g_ren);
    SDL_DestroySurface(surface);
}

int main(int argc,char** argv) {
    using terra_hitboxes::style_from_setting;
    static_assert(style_from_setting("") == Style::Wireframe);
    static_assert(style_from_setting("old") == Style::Wireframe);
    static_assert(style_from_setting("thick-outline") == Style::ThickOutline);
    static_assert(style_from_setting("filled") == Style::Filled);
    static_assert(terra_hitboxes::outline_width(2160) == 4.5f);
    prime();
    verify(1080, argc>1 ? argv[1] : nullptr);
    verify(2160, argc>1 ? argv[1] : nullptr);
    for (int height : {360,1080,2160}) verify_point_contrast(height, argc>1 ? argv[1] : nullptr);
}
