// Rev A stores the training dossiers as pictures. Keep the illustrations and
// score digits and typeset their captions with the disc's controller alphabet.
#include "saturn_training_text.inc"

template<size_t N>
static bool read_art(const char* path, std::array<uint8_t, N>& bytes) {
    uint32_t fad, size;
    if (!cdrom_find(path, &fad, &size) || size < N) return false;
    uint8_t sector[2352];
    for (size_t pos = 0; pos < N; pos += 2048) {
        if (!cdrom_read(fad + uint32_t(pos / 2048), sector)) return false;
        std::copy_n(sector + 16, std::min<size_t>(2048, N - pos), bytes.begin() + pos);
    }
    return true;
}

struct ExportTitle {
    std::array<uint16_t, 352 * 224> pixels{};
    bool ready = false;
    ExportTitle() {
        std::array<uint8_t, 226688> tiles;
        std::array<uint8_t, 16384> map;
        if (!read_art("TITLE/ENG_TTL.CGB", tiles) || !read_art("TITLE/ENG_TTL.PNB", map)) return;
        for (unsigned y = 0; y < 224; ++y) {
            for (unsigned x = 0; x < 352; ++x) {
                const int entry = 4 * (64 * (y / 8) + x / 8);
                const unsigned tile = (map[entry + 2] << 8) | map[entry + 3];
                const unsigned pos = 32 * tile + 2 * ((y % 8) * 8 + x % 8);
                // The bottom-right cell points to the blank tile following the file.
                if (pos + 1 >= tiles.size()) continue;
                pixels[y * 352 + x] = uint16_t(tiles[pos] << 8 | tiles[pos + 1]);
            }
        }
        ready = true;
    }
};

static const uint16_t* title_image() {
    // The Japanese title background is a 16x16 RGB tile map. Both title
    // phases use it, including the unattended PRESS START screen.
    if (!terra_language::uses_export_script()) return nullptr;
    const unsigned scene = ld16(roster::scene());
    const bool menu = (scene >> 8) == 2 && (reg(0x28) & 255) == 0x31 &&
                      vw(0x5d800) == 4 && vw(0x5d822) == 72 && vw(0x5d840) == 76;
    // Rev A's movie ends on an export title card in single-density mode.
    if (!menu && scene != 0x0f1a && scene != 0x0f1b) return nullptr;
    static const ExportTitle title;
    return title.ready ? title.pixels.data() : nullptr;
}

static std::array<uint8_t, 8192> menu_font;
static bool have_menu_font() {
    static const bool ready = read_art("BUP/SS_TX_AB.CGB", menu_font);
    return ready;
}

enum MenuInk : uint8_t { training_ink = 16, white = training_ink, amber, blue, dim, red };
constexpr uint8_t solid = 0x80;
static unsigned menu_glyph(char c) {
    switch (c) {
        case '.': return 188;
        case ',': return 189;
        case '-': return 187;
        case '/': return 183;
        case '?': return 178;
        case '!': return 190;
        case '&': return 191;
        case '\'': return 186;
        default: return glyph(c);
    }
}

static void fill(Plane& plane, int x, int y, int w, int h) {
    for (int row = y; row < y + h; ++row)
        std::fill_n(plane.begin() + row * columns + x, w, Cell{2, uint8_t(white | solid)});
}

static void label(Plane& plane, int x, int y, std::string_view value,
                  uint8_t color = white, int tall = 1, bool backed = false, int wide = 1) {
    for (char c : value) {
        if (x + wide > columns || y + 2 * tall > rows) break;
        const unsigned g = menu_glyph(c);
        for (int dy = 0; dy < 2 * tall; ++dy) {
            for (int dx = 0; dx < wide; ++dx) {
                plane[(y + dy) * columns + x + dx] = {uint16_t(3 + g + 64 * (dy / tall)),
                    uint8_t(color | (backed ? solid : 0)), uint8_t((wide - 1) | ((tall - 1) << 1)),
                    uint8_t(dx * 4), uint8_t((dy % tall) * 4)};
            }
        }
        x += wide;
    }
}

static int training_pixel(const Cell& cell, int x, int y, Pix& p) {
    constexpr uint32_t colors[] = {0xf8f4e8, 0xffb030, 0x91baff, 0xb0adb0, 0xff7050};
    int shade = 0;
    if (cell.tile >= 3) {
        const int px = cell.dx + ((x & 7) >> (cell.scale & 1)), py = cell.dy + ((y & 7) >> (cell.scale >> 1));
        const unsigned byte = menu_font[(cell.tile - 3) * 32 + py * 4 + px / 2];
        if ((cell.tile != 189 && cell.tile != 253) || px < 4) shade = (px & 1 ? byte : byte >> 4) & 15;
    }
    if (!shade && !(cell.palette & solid)) return 0;
    const uint32_t color = colors[(cell.palette & ~solid) - training_ink];
    p.rgb = shade > 1 ? color : shade ? 0x34303c : 0x100e16;
    p.msb = true;
    return 1;
}

static void paragraph(Plane& plane, int x, int y, int width, std::string_view words, bool backed = true) {
    while (!words.empty()) {
        size_t end = words.size();
        if (end > size_t(width)) end = words.rfind(' ', width);
        if (end == std::string_view::npos || end == 0) end = width;
        label(plane, x, y, words.substr(0, end), white, 1, backed);
        words.remove_prefix(end);
        if (!words.empty() && words.front() == ' ') words.remove_prefix(1);
        y += 2;
    }
}

static void training_main(Plane& ink, const Aircraft& craft, const Mission& mission, unsigned stage) {
    constexpr const char* items[] = {"Launch", "Aircraft", "Mission", "Records", "Exit"};
    constexpr const char* help[] = {"Start the score attack", "Left/Right select   A/C details",
        "Left/Right select   A/C briefing", "Left/Right change difficulty", "Return to title"};
    clear(ink, 1, 3, 9, 8);
    label(ink, 1, 4, "TRAINING", amber, 2);
    // The emblem includes its own Japanese company caption.
    clear(ink, 2, 13, 8, 12);
    label(ink, 2, 17, "JIN-SEI", dim);
    const unsigned menu_map = 0x78000;
    int selected = 0;
    for (int i = 0; i < 5; ++i) {
        const int y = 28 + 5 * i;
        const bool active = (name(menu_map, 2, y + 1) >> 12) == 0;
        if (active) selected = i;
        clear(ink, 2, y, 8, 4);
        label(ink, 2, y, items[i], active ? amber : blue, 2);
    }
    clear(ink, 10, 27, 33, 4);
    label(ink, 11, 28, help[selected], white);
    if (selected == 3) {
        clear(ink, 11, 7, 8, 12);
        label(ink, 12, 10, "HIGH", amber, 2);
        label(ink, 12, 14, "SCORES", amber, 2);
    } else {
        fill(ink, 28, 6, 14, 8);
        label(ink, 29, 8, "PILOT", amber);
        const std::string_view pilot = craft.pilot;
        label(ink, 29, 10, pilot.substr(0, pilot.find(' ')), white, 1, true);
        label(ink, 29, 12, pilot.substr(pilot.find(' ') + 1), white, 1, true);
        fill(ink, 11, 15, 10, 10);
        label(ink, 11, 17, craft.model, amber, 1, true);
        label(ink, 11, 20, craft.ship, white, 2, true);
    }
    fill(ink, 11, 33, 14, 13);
    char number[] = "STAGE 1";
    number[6] += char(stage);
    label(ink, 11, 34, number, amber, 1, true);
    paragraph(ink, 11, 38, 13, mission.location);
    fill(ink, 11, 46, 30, 5);
    paragraph(ink, 11, 46, 30, mission.objective);
}

static void training_details(Plane& ink, const Aircraft& craft, const Mission& mission, bool pilot, unsigned stage) {
    // Page turns can wrap or skip ahead. Identify the illustration the guest
    // actually uploaded from its top line of lettering on the scrolled map.
    const unsigned tx = 22 + (reg(0x94) & 1023) / 8, ty = 10 + (reg(0x96) & 1023) / 8;
    const unsigned plane = ((ty / 64) & 1) * 2 + ((tx / 64) & 1);
    const unsigned map = (reg(0x4c + 2 * (plane / 2)) >> (8 * (plane % 2))) & 63;
    const unsigned stamp = name(map * 8192, tx % 64, ty % 64);
    constexpr unsigned pilot_stamps[][4] = {{0xe599,0xe580,0xe592,0}, {0xe59e,0xe580,0xe591,0},
                                             {0xe59a,0xe580,0xe592,0}};
    constexpr unsigned mission_stamps[][4] = {{0xe591,0xe5a1}, {0xe592,0xe5a1,0xe5b1},
        {0xe591,0xe5a1,0xe5b0}, {0xe58d,0xe5a1,0xe5b1}, {0xe58e,0xe5a2,0xe5b2},
        {0xe5a4,0xe5b4,0xe5a1,0xe5b1}};
    const auto& stamps = pilot ? pilot_stamps[ld8(0x060916cc)] : mission_stamps[stage];
    const auto found = std::find(std::begin(stamps), std::end(stamps), stamp);
    if (found == std::end(stamps)) return;
    const unsigned part = unsigned(found - std::begin(stamps));
    const bool specs = pilot && part == 3;
    clear(ink, 1, 3, 16, 8);
    label(ink, 1, 4, pilot ? "AIRCRAFT FILE" : "MISSION FILE", amber, 2);
    clear(ink, 1, 46, 42, 9);
    label(ink, 2, 47, pilot ? "L/R change aircraft" : "L/R change mission", blue);
    label(ink, 2, 50, "A/C next   B return   Start launch", amber);
    if (specs) {
        fill(ink, 18, 24, 8, 7);
        label(ink, 16, 25, "FRONT", dim, 1, true);
        label(ink, 23, 25, "SIDE", dim, 1, true);
        label(ink, 18, 28, "TOP", dim, 1, true);
        fill(ink, 22, 31, 22, 20);
        label(ink, 23, 32, craft.model, amber, 1, true);
        label(ink, 23, 35, "Length", dim, 1, true); label(ink, 30, 35, craft.length, white, 1, true);
        label(ink, 23, 37, "Span", dim, 1, true); label(ink, 30, 37, craft.span, white, 1, true);
        label(ink, 23, 39, "Height", dim, 1, true); label(ink, 30, 39, craft.height, white, 1, true);
        label(ink, 23, 42, "Wide", dim, 1, true); label(ink, 30, 42, craft.wide_web, white, 1, true);
        label(ink, 23, 44, "Focus", dim, 1, true); label(ink, 30, 44, craft.focus_web, white, 1, true);
        label(ink, 2, 50, "A/C next   B return   Start launch", amber, 1, true);
        return;
    }
    // The body lettering sits on NBG3 over a striped panel. The labels on
    // the left are baked into the portrait or reconnaissance photograph.
    const char *body, *heading;
    if (pilot) {
        heading = part == 0 ? craft.pilot : craft.model;
        body = part == 0 ? craft.bio : part == 1 ? craft.design : craft.service;
        if (part == 0) {
            fill(ink, 2, 12, 16, 10);
            label(ink, 3, 15, craft.pilot, white, 1, true);
        }
    } else {
        body = mission.pages[part];
        if (!body) return;
        const bool location = part == 0 || (stage == 5 && part == 1);
        heading = location ? mission.location : mission.boss;
        // The Stage 3 target plate is lettered across its top.
        const int y = !location && stage == 2 ? 12 : 35;
        fill(ink, 2, y, 16, y == 12 ? 15 : 11);
        label(ink, 3, y + 4, heading, amber, 1, true);
    }
    clear(ink, 20, 8, 23, 38);
    label(ink, 21, 9, heading, amber);
    paragraph(ink, 21, 12, 21, body, false);
}

static bool training_page(Page& page) {
    const unsigned view = ld8(roster::scene() + 1);
    const unsigned ship = ld8(0x060916cc), stage = ld8(0x060916cd);
    if (view < 1 || view > 3 || ship >= 3 || stage >= 6 || !have_menu_font()) return false;
    page = {};
    if (view == 1) training_main(page.active, aircraft[ship], missions[stage], stage);
    else training_details(page.active, aircraft[ship], missions[stage], view == 2, stage);
    return true;
}

static void special_settings(Page& page) {
    clear(page.base, 2, 3, 12, 6);
    text(page.base, 2, 4, "SPECIAL", 10, 1, 2);
    constexpr const char* names[] = {"Extra controls", "Game loops", "Starting lives",
        "Starting bombs", "Credits", "Extra life", "Sound history"};
    for (int i = 0; i < 7; ++i) {
        const int y = 11 + i * 5;
        // Locked entries are drawn as question marks on the selection plane.
        if ((name(labels, 14, y + 1) >> 12) != 1) continue;
        const bool selected = (name(selections, 14, y + 1) >> 12) == 2;
        clear(page.base, 2, y, 23, 4);
        clear(page.active, 2, y, 23, 4);
        text(page.base, 4, y, names[i], 1);
        if (selected) text(page.active, 4, y, names[i], 2);
        if (i == 1) {
            const bool two = (name(selections, 25, y + 1) & 0xfff) == 0x185;
            const bool second = (name(selections, 29, y + 1) & 0xfff) == 0x187;
            clear(page.active, 25, y, 17, 4);
            text(page.active, 25, y, second ? "Start on loop 2" : two ? "End after loop 2" : "End after loop 1",
                 selected ? 2 : 1);
        }
        if (i == 2 || i == 3) {
            clear(page.base, 30, y, 4, 4);
            clear(page.active, 30, y, 4, 4);
        }
    }
}

static bool special_page(Page& page) {
    const unsigned title = name(labels, 2, 3);
    if (title != 0x881 && title != 0xa81 && title != 0x681) return false;
    page = {};
    if (title == 0x881) special_settings(page);
    if (title == 0xa81) {
        clear(page.base, 2, 3, 15, 6);
        text(page.base, 2, 4, "EXTRA CONTROLS", 10);
    }
    if (title == 0x681 && have_menu_font()) {
        clear(page.base, 2, 3, 16, 8);
        label(page.base, 2, 5, "MUSIC GALLERY", amber, 2);
        clear(page.base, 1, 37, 21, 16);
        constexpr const char* keys[] = {"Left/Right  Track", "Up/Down     Game",
                                          "A           Play", "B           Stop", "Start       Return"};
        for (int i = 0; i < 5; ++i) label(page.base, 2, 38 + i * 3, keys[i], white);
        const bool sorcer = (name(selections, 10, 31) & 0xfff) == 0x5d;
        const int credit = name(selections, 11, 31) & 0xfff;
        const char* composer = sorcer ? "Atsuhiro Motoyama" : credit == 6 ? "Manabu Namiki" :
                               credit == 14 ? "Hitoshi Sakimoto" : "Masaharu Iwata";
        clear(page.active, 2, 31, 20, 4);
        label(page.active, 2, 31, "Music by", dim);
        label(page.active, 2, 33, composer);
        if (sorcer || credit != 6) {
            // The background plane supplies the original cover illustration.
            page.crop_cover = true;
            label(page.active, 24, 39, sorcer ? "SORCER" : "KINGDOM", amber, 2, true, 2);
            label(page.active, 24, 43, sorcer ? "STRIKER" : "GRANDPRIX", white, 2, true, 2);
        }
    }
    return true;
}

static bool controls_demo(Page& page) {
    constexpr unsigned map = 0x6e000;
    // Rev A emits a blank large-font tile where the cartridge emits the
    // heading and button capitals. The surviving lowercase tiles identify
    // each cue at its native start and end, even when loading a saved frame.
    if (name(map, 2, 4) != 0x4c00 || !have_menu_font()) return false;
    page = {};
    clear(page.active, 0, 4, 44, 13);
    label(page.active, 2, 4, "HOW TO USE", amber);
    label(page.active, 3, 6, "THE CONTROLS", amber);
    const int letter = name(map, 4, 12) & 0xfff;
    if (name(map, 3, 12) == 0xfc00) {
        label(page.active, 2, 11, "Hold A to aim at enemies inside the WEB.");
    } else if (letter == 0xc05) {
        label(page.active, 2, 11, "Release A to fire the tracking laser.");
    } else if (letter == 0xc08) {
        label(page.active, 2, 11, "Lock on before bombing to scatter bombs");
        label(page.active, 2, 13, "among your targets.");
    } else if (letter == 0xc0f) {
        if ((name(map, 11, 12) & 0xfff) == 0xc13) {
            label(page.active, 2, 11, "Press C to switch the tracking laser");
            label(page.active, 2, 13, "between wide and focused targeting.");
        } else {
            label(page.active, 2, 11, "Press B to attack with a powerful bomb.");
        }
    }
    return true;
}
