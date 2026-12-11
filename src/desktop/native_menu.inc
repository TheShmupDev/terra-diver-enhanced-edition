#pragma once
#include "hud_text.inc"
#include "native_overlay_raster.h"

// Menus share the active picture's coordinate system, including its borders,
// integer/aspect scaling and interlaced modes. Nothing is written into VRAM.
namespace native_menu {
constexpr int width = 352, height = 224;
constexpr auto& blue = score_notice::hud_ink;
constexpr auto& fire = score_notice::warm;
enum Ink { Ice, Gold, Dim };
enum Align { Left, Centre, Right };

struct Grid {
    int sx, sy, ox, oy;
    Grid(int w, int h) : sx(w >= 640 ? 2 : 1), sy(h >= 384 ? 2 : 1),
        ox((w - width*sx)/2), oy((h - height*sy)/2) {}
};

static bool pointer(float& x, float& y) {
    if (g_tex_w <= 0 || g_tex_h <= 0) return false;
    const auto r = picture_layout(g_out_w, g_out_h, g_tex_w, g_tex_h, bios_pal(), picture_scale).display;
    if (r.w <= 0 || r.h <= 0 || x < r.x || y < r.y || x >= r.x+r.w || y >= r.y+r.h) return false;
    const Grid grid(g_tex_w, g_tex_h);
    x = ((x - r.x) * g_tex_w / r.w - grid.ox) / grid.sx;
    y = ((y - r.y) * g_tex_h / r.h - grid.oy) / grid.sy;
    return true;
}

// Keep the stock life marker and lettering across scene changes. Sample only
// during startup until both banks have appeared in the game's graphics memory.
static std::array<uint8_t,32> life;
static bool have_life;
static void cache_tiles(bool paused) {
    static bool ready;
    static Uint64 next;
    if (ready || (!paused && SDL_GetTicks() < next)) return;
    next = SDL_GetTicks() + 250;
    const auto* icon = g_vdp2_vram + 0x74000 + 0xc5*32;
    if (!have_life && sh2_crc32(icon,life.size()) == 0x22ed5bf2) {
        std::copy_n(icon,life.size(),life.begin());
        have_life = true;
    }
    ready = hud_text::original_font() && have_life;
}

// Esc is also available while the BIOS is starting, before any game tiles
// exist. Rasterize SDL's built-in 8x8 alphabet once for that interval only.
static const score_notice::HudFont& menu_font() {
    if (const auto* original = hud_text::original_font()) return *original;
    static const auto startup = [] {
        score_notice::HudFont font{};
        auto* surface = SDL_CreateSurface(95*8, 8, SDL_PIXELFORMAT_ARGB8888);
        if (!surface) return font;
        if (auto* renderer = SDL_CreateSoftwareRenderer(surface)) {
            SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
            SDL_RenderClear(renderer);
            SDL_SetRenderDrawColor(renderer, 255, 255, 255, 255);
            for (int i = 0; i < 95; ++i) {
                const char glyph[] = {char(i + 32), 0};
                SDL_RenderDebugText(renderer, float(i*8), 0, glyph);
            }
            SDL_FlushRenderer(renderer);
            for (int y = 0; y < 8; ++y) {
                const auto* line = reinterpret_cast<const Uint32*>(static_cast<Uint8*>(surface->pixels) + y*surface->pitch);
                for (int x = 0; x < 95*8; ++x)
                    if (line[x] & 255) font[(x/8)*32 + y*4 + (x%8)/2] |= (13 - y*5/7) << ((x&1) ? 0 : 4);
            }
            SDL_DestroyRenderer(renderer);
        }
        SDL_DestroySurface(surface);
        return font;
    }();
    return startup;
}

static std::string ascii(std::string_view s) {
    std::string out;
    for (unsigned char ch : s) {
        if (ch >= 0x80 && ch < 0xc0) continue;
        out += ch >= 32 && ch < 127 ? char(ch) : ' ';
    }
    return out;
}

static int span(std::string_view s) {
    int width = 0;
    for (char ch : s) width += score_notice::advance(ch);
    return width;
}

struct Canvas {
    terra_native_overlay::Raster& raster;
    Grid grid;
    const score_notice::HudFont& font;
    Canvas(terra_native_overlay::Raster& r, int w, int h) : raster(r), grid(w,h), font(menu_font()) {}
    void dim(Uint8 alpha = 136) const {
        raster.rect(0,0,width*grid.sx+2*grid.ox,height*grid.sy+2*grid.oy,{0,0,0,alpha});
    }
    void fill(int x, int y, int w, int h, uint32_t rgb, Uint8 opacity = 255) const {
        const int left = grid.ox + x*grid.sx, top = grid.oy + y*grid.sy;
        raster.rect(left, top, left+w*grid.sx, top+h*grid.sy,
                    {Uint8(rgb>>16), Uint8(rgb>>8), Uint8(rgb), opacity});
    }
    void fill(SDL_FRect r, uint32_t rgb) const { fill(int(r.x), int(r.y), int(r.w), int(r.h), rgb); }
    void panel(SDL_FRect r) const {
        const int x=int(r.x), y=int(r.y), w=int(r.w), h=int(r.h);
        fill(x-1,y-1,w+2,h+2,blue[1]);
        fill(r,blue[5]);
        fill(x+1,y+1,w-2,h-2,blue[2]);
        for (int a : {x,x+w-10}) for (int b : {y,y+h-1}) fill(a,b,10,1,blue[8]);
    }
    void text(SDL_FRect r, std::string_view raw, Ink ink = Ice, Align align = Left, int scale = 1) const {
        if (raw.empty() || r.w < 8) return;
        auto s = ascii(raw);
        if (scale > 1 && span(s)*scale > r.w) scale = 1;
        if (span(s) > r.w) {
            while (!s.empty() && span(s)+16 > r.w) s.pop_back();
            s += r.w >= 16 ? ".." : ".";
        }
        int left = int(r.x) + (align == Left ? 0 : (int(r.w)-span(s)*scale)/(align == Centre ? 2 : 1));
        const int top = int(r.y) + (int(r.h)-8*scale)/2;
        for (char ch : s) {
            if (ch == ' ') { left += 4*scale; continue; }
            const auto* tile = font.data() + (ch-' ')*32;
            for (int y=0; y<8; ++y) for (int x=0; x<score_notice::advance(ch); ++x) {
                const int i = (tile[y*4+x/2] >> (x&1 ? 0 : 4)) & 15;
                if (i == 0) continue;
                const auto rgb = i < 8 || i > 13 ? blue[i] :
                    ink == Gold ? fire[i-8] : ink == Dim ? blue[8+(i-8)/3] : blue[i];
                fill(left+x*scale, top+y*scale, scale, scale, rgb);
            }
            left += score_notice::advance(ch)*scale;
        }
    }
    void lines(SDL_FRect r, std::string_view value, Ink ink = Ice, Align align = Left) const {
        for (const auto& line : score_notice::wrap_lines(ascii(value), r.w, [](std::string_view ch) {
            return float(score_notice::advance(ch.front()));
        })) {
            if (r.h < 9) break;
            text({r.x,r.y,r.w,10},line,ink,align);
            r.y += 10; r.h -= 10;
        }
    }
    void cursor(SDL_FRect r) const {
        if (!have_life) { text({r.x+3,r.y,10,r.h},">",Gold); return; }
        // Rotate the game's 1P ship to point at the selected row.
        for (int y=0; y<8; ++y) for (int x=0; x<8; ++x) {
            const int i = (life[y*4+x/2] >> (x&1 ? 0 : 4)) & 15;
            if (i) fill(int(r.x)+11-y,int(r.y)+(int(r.h)-8)/2+x,1,1,
                        i>=8 && i<=13 ? fire[i-8] : blue[i]);
        }
    }
    void focus(SDL_FRect r) const {
        fill(r,blue[5]);
        fill(int(r.x),int(r.y),2,int(r.h),fire[2]);
    }
    void button(SDL_FRect r, std::string_view label, bool chosen = false) const {
        if (chosen) focus(r);
        else fill(r,blue[3]);
        text(r,label,chosen ? Gold : Ice,Centre);
    }
};

static std::string key(const OpenPad* pad, SDL_GamepadButton b, const char* keyboard);
} // namespace native_menu
