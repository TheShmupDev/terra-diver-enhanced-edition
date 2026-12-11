// c++ -std=c++20 -Isrc qa/next_extend.cpp -o /tmp/test-next-extend
// Also compile with -DTERRA_STV for the Arcade host entrypoint.
#include <algorithm>
#include <array>
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>
#include "next_extend.h"
#include "desktop/hud_slots.h"
#include "desktop/native_hud_mask.h"

#ifdef TERRA_STV
static constexpr auto game = terra_extend::arcade;
#else
static constexpr auto game = terra_extend::saturn;
#endif

struct Frame { int w, h; std::vector<uint32_t> px; };
static bool palette_available = true;
static terra_hud::Layout layout;
static uint16_t scene, pilots;
static uint32_t tick, threshold;
static unsigned threshold_reads;
static uint8_t g_vdp2_vram[0x76000];

static terra_hud::Layout hud_layout() {
    auto current = layout;
    current.playing_p2 = (pilots & 0xff) != 0;
    return current;
}

static uint16_t ld16(uint32_t address) {
    if (address == game.scene) return scene;
    assert(address == game.pilots);
    return pilots;
}

static uint32_t ld32(uint32_t address) {
    if (address == game.tick) return tick;
    assert(address == game.threshold);
    ++threshold_reads;
    return threshold;
}

static bool vdp2_rank_palette(bool fading, uint32_t (&palette)[16]) {
    assert(!fading);
    for (unsigned i = 0; i < 16; ++i) palette[i] = i;
    return palette_available;
}

#include "../src/desktop/next_extend.inc"

int main() {
    scene = 0x0602; pilots = 0x0200; tick = 120;
    // Put one identifiable pixel in each of the ROM-font stand-in tiles.
    for (int glyph = '0'; glyph <= 'Z'; ++glyph)
        g_vdp2_vram[0x74000 + glyph * 32] = uint8_t(1 + glyph % 15) << 4;
    for (int scale : {1, 2}) {
        Frame picture{320 * scale, 224 * scale, std::vector<uint32_t>(320 * 224 * scale * scale)};
        auto check = [&](const char* expected) {
            std::fill(picture.px.begin(), picture.px.end(), 0);
            terra_next_extend_field(picture);
            const int len = int(std::strlen(expected));
            const int top = 0;
            const int left = (320 - 8 - len * 8) * scale;
            unsigned dots = 0;
            for (int i = 0; i < len; ++i) {
                if (expected[i] == ' ') continue;
                for (int y = 0; y < scale; ++y)
                    for (int x = 0; x < scale; ++x) {
                        assert(picture.px[(top + y) * picture.w + left + i * 8 * scale + x] ==
                               unsigned(1 + expected[i] % 15));
                        ++dots;
                    }
            }
            assert(std::count_if(picture.px.begin(), picture.px.end(), [](unsigned v) { return v != 0; }) == dots);
        };

        threshold = 3000000;
        layout = {};
        const unsigned reads = threshold_reads;
        check("");
        layout.extend = terra_hud::Position::TopRight;
        check(""); // The idle P2 prompt owns this slot by default.
        assert(threshold_reads == reads);
        layout.prompt = terra_hud::Position::Off;
        check("EXT 3000000");
        threshold = 6000000;
        check("EXT 6000000");
        threshold = 0;
        check("");

        // Arbitrary guest configuration is passed through, never guessed
        // from score, difficulty, edition presets or the scoring fixes flag.
        threshold = 12345678;
        check("EXT 12345678");
        palette_available = false;
        check("");
        palette_available = true;

        const unsigned before_join = threshold_reads;
        pilots = 0x0202; check(""); // Live P2 reclaims Top right even with the prompt off.
        pilots = 0x0002; check(""); // P2 only
        assert(threshold_reads == before_join);
        pilots = 0x0200; check("EXT 12345678");

        const unsigned before_suppression = threshold_reads;
        layout.extend = terra_hud::Position::BottomRight; // Also test guest suppression in a free slot.
        pilots = 0x0202; check("");
        pilots = 0x0002; check("");
        pilots = 0x0000; check(""); // Continue/last death
        pilots = 0x0200;
        tick = 0; check(""); // Stage startup
        tick = 120;
        scene = 0x0606; check(""); // Game over fade
        scene = 0x0202; check(""); // Title screen
        assert(threshold_reads == before_suppression);

        layout.extend = terra_hud::Position::TopRight;
        scene = 0x0702;
#ifdef TERRA_STV
        check(""); // Attract demo
#else
        check("EXT 12345678"); // Saturn training dispatch
#endif
        scene = 0x0602;
    }
}
