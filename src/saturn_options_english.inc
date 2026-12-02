// Rev A draws Options artwork on NBG1 and draws the current selections over
// it on NBG3. Substitute only those cells during scanout. Input, scores,
// sound playback, the underlying tilemaps and save states stay guest-owned.
namespace saturn_options {
constexpr int columns = 44, rows = 56;
constexpr unsigned labels = 0x5e000, selections = 0x72000;

struct Cell {
    uint16_t tile;
    uint8_t palette, scale, dx, dy;
};
using Plane = std::array<Cell, rows * columns>;
struct Page { Plane base, active; bool crop_cover = false; };

static uint16_t name(unsigned bank, int x, int y) {
    return vw(bank + 2 * (64 * y + x));
}

// Zero delegates to the guest. Tile one is transparent.
static void clear(Plane& map, int x, int y, int width, int height) {
    for (int row = y; row < y + height; ++row)
        std::fill_n(map.begin() + row * columns + x, width, Cell{1});
}

static unsigned glyph(char c) {
    if (c >= 'a' && c <= 'z') return 1 + c - 'a';
    if (c >= 'A' && c <= 'Z') return 27 + c - 'A';
    if (c >= '1' && c <= '9') return 53 + c - '1';
    return c == '0' ? 62 : 0;
}

static void text(Plane& map, int x, int y, std::string_view value, uint8_t palette,
                 int wide = 1, int tall = 2) {
    // The small alphabet used by the original controller setup is resident on
    // all three pages. Each character has two tiles, 64 apart in the atlas.
    for (const char letter : value) {
        if (x + wide > columns) break;
        for (int cy = 0; cy < 2 * tall; ++cy) {
            const auto tile = uint16_t(0x3ec0 + glyph(letter) + (cy / tall) * 64);
            for (int cx = 0; cx < wide; ++cx)
                map[(y + cy) * columns + x + cx] = {tile, palette, uint8_t((wide - 1) | ((tall - 1) << 1)),
                                      uint8_t(cx * 4), uint8_t((cy % tall) * 4)};
        }
        x += wide;
    }
}

static void main_page(Page& page) {
    auto& base = page.base;
    auto& active = page.active;
    constexpr const char* labels_en[] = {"Difficulty", "Controller setup", "Audio mode", "High scores",
                                         "Sound test", "Audio balance"};
    constexpr int markers[] = {6, 4, 5, 2, 2, 2};
    for (int row = 0; row < 6; ++row) {
        const int y = 11 + 5 * row;
        const int width = row == 5 ? 22 : 19;
        clear(base, 1, y, width, 4);
        clear(active, 1, y, width, 4);
        text(base, 2, y, labels_en[row], 1);
        const int ink = name(selections, markers[row], y + 1) >> 12;
        if (ink) text(active, 2, y, labels_en[row], ink);
    }

    clear(base, 18, 11, 26, 4);
    clear(active, 18, 11, 26, 4);
    text(base, 18, 11, "Easy", 2);
    text(base, 39, 11, "Hard", 2);
    constexpr const char* levels[] = {"Easiest", "Easier", "Easy", "Normal", "Arcade normal",
                                      "Challenging", "Brutal", "Extreme"};
    clear(base, 23, 15, 20, 5);
    for (int level = 0; level < 8; ++level) {
        const char number = char('1' + level);
        const std::string_view digit(&number, 1);
        text(base, 23 + 2 * level, 11, digit, 1);
        if (name(selections, 24 + 2 * level, 12) >> 12 == 2) {
            text(active, 23 + 2 * level, 11, digit, 2);
            std::string_view label = levels[level];
            text(base, 42 - int(label.size()), 16, label, 3);
        }
    }

    clear(base, 22, 21, 18, 4);
    clear(active, 22, 21, 18, 4);
    for (int mode = 0; mode < 2; ++mode) {
        const int x = mode ? 33 : 23;
        const char* label = mode ? "Mono" : "Stereo";
        text(base, x, 21, label, 1);
        if (name(selections, mode ? 32 : 23, 22) >> 12 == 2)
            text(active, x, 21, label, 2);
    }

    for (int side = 0; side < 2; ++side) {
        const int x = side ? 32 : 10;
        const auto label = side ? "Effects" : "Music";
        clear(base, x, 41, side ? 11 : 8, 4);
        clear(active, x, 41, side ? 11 : 8, 4);
        text(base, x, 41, label, 2);
        if (name(selections, x, 42) >> 12 == 1) text(active, x, 41, label, 1);
    }

    if (name(labels, 3, 48) == 0x2e32) {
        clear(base, 2, 48, 40, 4);
        text(base, 4, 48, "More options are in Special Settings", 2);
    }

    // Tracks 000–021 have Japanese title artwork. Later sound effects
    // already have English names. Read the three displayed decimal digits.
    constexpr const char* tracks[] = {
        "Gurentai Scroll", "Coin Sound", "Pilot Selection", "Ignition and Launch",
        "Over Ota Ward", "Gambiter Appears", "Satellite Orbit", "Into the Abyss",
        "Through the Clouds", "Gale of Descenter", "Shadowed City", "Victimizer Assault",
        "Arctic Oil Base", "Swirling Sea Wind", "Mars Entry", "Surface Barrage",
        "Arsenal Explosion", "Gambiter Returns", "Final Curtain", "Gurentai Funeral",
        "High Earners", "Company Offices"
    };
    int track = 0;
    for (int x : {21, 23, 25}) {
        const int digit = (name(selections, x, 32) & 0xfff) - 0xa7;
        if (digit < 0 || digit > 18 || digit % 2) return;
        track = track * 10 + digit / 2;
    }
    if (track < int(std::size(tracks))) {
        clear(active, 16, 31, 28, 4);
        char number[] = {'0', char('0' + track / 10), char('0' + track % 10), 0};
        const uint8_t palette = name(selections, 21, 32) >> 12;
        text(active, 17, 31, number, palette);
        text(active, 23, 31, tracks[track], palette);
    }
}

#include "saturn_training_english.inc"

static bool prepare(Page& page) {
    if (terra_language::active != terra_language::Full) return false;
    const unsigned scene = ld8(roster::scene());
    if (scene == 8) return training_page(page);
    if (scene == 14) return controls_demo(page);
    if (scene == 17) return special_page(page);
    if (scene != 16) return false;
    const auto title = name(labels, 2, 3);
    const bool main = title == 0xc01, controls = title == 0xa01, scores = title == 0xbaa;
    if (!main && !controls && !scores) return false;
    page = {};
    clear(page.base, 2, 3, 20, 6);
    text(page.base, 2, 4, main ? "OPTIONS" : controls ? "CONTROLS" : "SCORES", 10, 2);
    if (main) main_page(page);
    if (scores) {
        clear(page.base, 27, 4, 17, 7);
        text(page.base, 27, 4, "Continues do not", 2, 1, 1);
        text(page.base, 27, 7, "count for scores", 2, 1, 1);
        constexpr const char* suffixes[] = {"st", "nd", "rd", "th", "th"};
        for (int rank = 0; rank < 5; ++rank) {
            clear(page.base, 4, 12 + 8 * rank, 3, 6);
            text(page.base, 4, 14 + 8 * rank, suffixes[rank], 10);
        }
    }
    return true;
}

static int pixel(const Cell* cells, int x, int y, Pix& pixel) {
    if (x >= columns * 8 || y >= rows * 8) return -1;
    const auto& cell = cells[(y / 8) * columns + x / 8];
    if (!cell.tile) return -1;
    if (cell.tile == 1) return 0;
    if (cell.palette >= training_ink) return training_pixel(cell, x, y, pixel);
    const int px = cell.dx + ((x & 7) >> (cell.scale & 1));
    const int py = cell.dy + ((y & 7) >> (cell.scale >> 1));
    const int packed = vb(cell.tile * 32 + 4 * py + px / 2);
    const int ink = (px & 1 ? packed : packed >> 4) & 15;
    if (!ink) return 0;
    // Menu artwork uses different greyscale ramps from the controller font.
    // Preserve its shadow and use the native palette for selection and fades.
    const int tone = cell.palette <= 3 && ink > 1 ? 15 : ink;
    pixel.rgb = cram(0x600 + cell.palette * 16 + tone, &pixel.msb);
    return 1;
}
} // namespace saturn_options
