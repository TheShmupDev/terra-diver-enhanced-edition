// c++ -std=c++20 -Isrc qa/rank_units.cpp -o /tmp/test-rank-units
// Also compile with -DTERRA_STV for the Arcade variant of the host.
#include <algorithm>
#include <array>
#include <cassert>
#include <cstring>
#include <map>
#include <string>
#include <vector>
#include "desktop/rank_location.h"

struct Frame { int w, h; std::vector<uint32_t> px; };
struct SH2Module { uint32_t base; const char* name; };
static uint8_t ld8(uint32_t) { return 2; } // Playing dispatch phase.
static uint16_t ld16(uint32_t) { return 0; } // Keep the unrelated Extend HUD off.
static uint32_t ld32(uint32_t) { return 0; }
static int sh2_active_slots() { return 0; }
static const SH2Module* sh2_active_slot(int) { return nullptr; }
static uint64_t video_frame_ns() { return 0; }
static uint8_t g_vdp2_vram[0x76000];
static Frame* g_last;
static bool crt_dirty;
static int active_crt, g_tex_w, g_tex_h;
static void* g_tex;
static void SDL_UpdateTexture(void*, void*, const void*, int) {}
static bool writable = true, notified;
static bool host_settings_save() { return writable; }
static void host_notify(const char*, const char*) { notified = true; }
static struct Settings {
    std::map<std::string, std::string> values;
    std::string get(const char*, const char* key) const {
        const auto found = values.find(key);
        return found == values.end() ? "" : found->second;
    }
    void set(const char*, const char* key, std::string_view value) { values[key] = value; }
    bool flag(const char*, const char*) const { return false; }
} g_settings;

bool vdp2_rank_palette(bool, uint32_t (&palette)[16]) {
    for (unsigned i = 0; i < 16; ++i) palette[i] = i;
    return true;
}
void vdp2_remove_hi_score(Frame&) {}
#include "../src/desktop/rank_hud.inc"

int main() {
    constexpr uint32_t background = 0xff00ffu;
    const auto ink = [](char glyph) { return 1 + unsigned(glyph) % 15; };
    for (char glyph : std::string("RANK0123456789%"))
        g_vdp2_vram[0x74000 + glyph * 32] = uint8_t(ink(glyph) << 4);
    Frame frame{352, 224, std::vector<uint32_t>(352 * 224, background)};
    const int y = 208 * frame.w;
    rank_source = &frame;
    load_rank_display();  // Existing INIs have no rank_units key.
    assert(rank_units == terra_rank::Units::Absolute);
    g_settings.set("display", "rank_units", "absolute");
    load_rank_display();
    assert(rank_units == terra_rank::Units::Absolute);
    rank_history.current = 255;
    rank_history.visible = true;
    rank_history.append(237);
    rank_history.append(244);
    paint_rank(frame);

    const auto label = [&](const std::string& expected) {
        for (int i = 0; i < int(expected.size()); ++i) {
            const auto color = expected[i] == ' ' ? background : ink(expected[i]);
            assert(frame.px[y + 24 + i * 8] == color);
        }
    };
    const auto graph = [&] {
        std::vector<uint32_t> result;
        for (int row = y; row < y + 8 * frame.w; row += frame.w)
            result.insert(result.end(), frame.px.begin() + row + 89, frame.px.begin() + row + 128);
        return result;
    };
    label("RANK 255");
    const auto graph_before = graph();
    const auto top = frame.px;

    set_rank_units(1);
    assert(g_settings.get("display", "rank_units") == "percentage");
    label("RANK 100");
    load_rank_display();
    assert(rank_units == terra_rank::Units::Percentage);
    assert(frame.px[y + 88] == background); // Gap, never a percent glyph.
    assert(graph() == graph_before);
    assert(rank_history.current == 255 && rank_history.ago(0) == 244);
    assert(std::equal(frame.px.begin(), frame.px.begin() + y, top.begin()));

    // A failed durable save leaves the user's current setting and HUD intact.
    writable = false;
    set_rank_units(0);
    assert(notified && g_settings.get("display", "rank_units") == "percentage");
    label("RANK 100");
    assert(graph() == graph_before);
    writable = true;
    set_rank_units(0);
    label("RANK 255");
    assert(graph() == graph_before);

    // Graph-only never receives a numeric label in either mode.
    rank_display = RankDisplay::Graph;
    refresh_rank();
    auto graph_only = frame.px;
    set_rank_units(1);
    assert(frame.px == graph_only);

    // Credits can already be on screen before a pilot joins. Both a saved
    // preference and an in-menu change must arm capture for the next scanout.
    assert(!hud_playing() && !terra_hud_stock::request_credits);
    g_settings.set("display", terra_hud::credits_key, "off");
    load_rank_display();
    assert(terra_hud_stock::request_credits);
    set_credits_position(int(terra_hud::default_credits));
    assert(!terra_hud_stock::request_credits);
    set_credits_position(int(terra_hud::Position::Off));
    set_p2_prompt_position(1);
    assert(terra_hud_stock::request_credits && terra_hud_stock::request_prompt);
}
