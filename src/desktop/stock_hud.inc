#include "hud_stock_text.h"

static void request_stock_hud() {
    const bool active = hud_playing();
    const auto layout = hud_layout();
    terra_hud_stock::request_credits = active && credits_position != terra_hud::default_credits;
    terra_hud_stock::request_prompt = active && !layout.playing_p2 && player2_prompt_position == terra_hud::Position::Off;
}

static void draw_stock_hud(terra_native_overlay::Raster& raster, int width, int height, const uint32_t* raw) {
    using namespace terra_hud_stock;
    if ((!request_credits && !request_prompt) || !hud_playing() || capture_field != sat_vblanks()) return; // Original title/continue/game-over pixels are never replaced.
    auto* mask = terra_native_hud::mask(width,height);
    if (!mask) return;
    const auto layout = hud_layout();
    auto strip = [&](const Cut& cut, bool require_all = true) {
        if (require_all ? !cut.ready(width,height) : !cut.any_rows(width,height)) return false;
        // Do not mix a previous scanout's background with a paused or
        // replaced frame. All matching NBG3 ink has to be the same first.
        bool marked = false;
        for (int y=0; y<rows; ++y) if (cut.complete & (1u<<y)) for (int x=0; x<cut.w; ++x) {
            const int index=y*max_width+x;
            if (!cut.ink[index]) continue;
            marked = true;
            if (raw[(cut.y+y)*width+cut.x+x]!=cut.before[index]) return false;
        }
        if (!marked) return false;
        for (int y=0; y<rows; ++y) if (cut.complete & (1u<<y)) for (int x=0; x<cut.w; ++x) {
            const int index=y*max_width+x;
            if (!cut.ink[index]) continue;
            const int sx=cut.x+x, sy=cut.y+y;
            const auto rgb=cut.behind[index];
            raster.rect(sx,sy,sx+1,sy+1,{Uint8(rgb>>16),Uint8(rgb>>8),Uint8(rgb),255});
            mask[sy*width+sx]=0;
        }
        return true;
    };
    if (request_prompt && !layout.playing_p2 && player2_prompt_position == terra_hud::Position::Off)
        strip(prompt_cut,false);

    if (!request_credits || credits_position == terra_hud::default_credits || !credits_cut.ready(width,height)) return;
    const auto destination = layout.visible(terra_hud::Item::Credits);
    if (destination == terra_hud::Position::Off) { strip(credits_cut); return; }
    uint32_t palette[16];
    if (!vdp2_rank_palette(false,palette)) return;
    const auto [left,top] = terra_hud::extend_origin(destination,width,height,credits_cut.w,
        hud_layout().center_width(terra_hud::Position::BottomCenter), hud_layout().center_width(terra_hud::Position::TopCenter));
    if (left<0 || left+credits_cut.w>width || top<0 || top+rows>height) return;
    if (!strip(credits_cut)) return;
    for (int i=0; i<credits_cut.w/8; ++i) {
        const unsigned ch = credits_cut.label[i];
        if (ch<32 || ch>126) continue;
        const auto* tile = g_vdp2_vram + 0x74000 + ch*32u;
        for(int y=0;y<rows;++y) for(int x=0;x<8;++x) {
            const auto packed=tile[y*4+x/2];
            const unsigned ink=(x&1 ? packed : packed>>4)&15;
            if (!ink) continue;
            const auto rgb=palette[ink];
            const int sx=left+i*8+x, sy=top+y;
            // Never overpaint remaining stock HUD (score/lives, live P2).
            if (mask[sy*width+sx]) continue;
            raster.rect(sx,sy,sx+1,sy+1,{Uint8(rgb>>16),Uint8(rgb>>8),Uint8(rgb),255});
            mask[sy*width+sx]=1;
        }
    }
}
