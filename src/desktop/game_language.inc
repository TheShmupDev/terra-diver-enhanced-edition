// The two Sega programs select their own English text and art during startup.
#include "oubu_roster.h"
#include <cstring>
#include <iterator>
#include <string_view>
#ifndef TERRA_STV
static void english_title_choice(SH2Context&, uint32_t) {
    // Rev A's Saturn-only title menu always draws Japanese labels. Keep its
    // arrows and background and use the large capitals already in its tile bank.
    constexpr std::string_view choices[] = {"LAUNCH", "TRAINING", "OPTIONS"};
    const unsigned cursor = ld8(0x06094f68);
    const std::string_view label = cursor < std::size(choices) ? choices[cursor] :
        (ld8(0x060901a4) ? "SPECIAL ON" : "SPECIAL OFF");
    constexpr uint32_t map = 0x25e72000;
    for (int y = 43; y < 49; ++y)
        for (int x = 11; x < 36; ++x)
            st16(map + 2 * (y * 64 + x), 0x0a00);
    // The title font packs I into one tile and M and W into three tiles.
    constexpr int first_tile[] = {0,2,4,6,8,10,12,14,16,17,19,21,23,26,
                                  28,30,32,34,36,38,40,42,44,47,49,51,53};
    auto width = [&](char ch) {
        return ch == ' ' ? 1 : first_tile[ch - 'A' + 1] - first_tile[ch - 'A'];
    };
    int tiles = 0;
    for (char ch : label) tiles += width(ch);
    int x = 22 - tiles / 2;
    for (char ch : label) {
        if (ch != ' ') {
            const int glyph = 0xce00 + first_tile[ch - 'A'];
            for (int y = 0; y < 3; ++y) {
                const uint32_t at = map + 2 * ((44 + y) * 64 + x);
                for (int column = 0; column < width(ch); ++column)
                    st16(at + 2 * column, glyph + 64 * y + column);
            }
        }
        x += width(ch);
    }
}

static void english_city_caption(SH2Context& cpu, uint32_t) {
    // Rev A points the first city's caption into STG_E even after STG_B
    // replaces that overlay. Other stages contain their own location scripts.
    const SH2Module* stage = nullptr;
    for (int i = 0; i < sh2_active_slots(); ++i) {
        const auto* module = sh2_active_slot(i);
        if (module && std::strcmp(module->name, "STG_B") == 0) {
            stage = module;
            break;
        }
    }
    if (!stage) return;
    constexpr unsigned offset = 0x11bcc, length = 55;
    uint32_t fad, size;
    uint8_t raw[2352];
    // Append to the current overlay in its 128 KiB bank. Guest save states
    // thus keep both the string and the text reader's cursor together.
    cpu.r[4] = stage->base + stage->size;
    constexpr unsigned data = 16 + offset % 2048;
    static_assert(offset % 2048 + length <= 2048);
    if (cdrom_find("STG_E/STG_E.BIN", &fad, &size) && size >= offset + length &&
        cdrom_read(fad + offset / 2048, raw) && raw[data + length - 1] == 0x80) {
        sh2_mem_write(cpu.r[4], raw + data, length);
    } else {
        st8(cpu.r[4], 0x80); // End the caption safely if the disc read failed.
        sat_note("Could not read the Stage 1 English caption from the Saturn disc.");
    }
}
#endif

static void load_game_language(const Settings& settings) {
    using namespace terra_replay;
    roster::set(mode == Mode::Play ? tape.four_ships : settings.flag("game", roster::setting()));
    if (mode == Mode::Record) tape.four_ships = roster::enabled;
    bool english = settings.get("game", "language") == "english";
    if (mode == Mode::Record) tape.english = english;
    roster::english = mode == Mode::Play ? tape.english : english;
    if (!roster::english) return;
    // Set the Japanese/export text selector just before the game stores it.
    // The console region and cabinet configuration still come from the media.
#ifdef TERRA_STV
    sh2_hook_set(0x06005870, 2, 1);
#else
    sh2_hook_set(0x06007834, 3, 1);
    sh2_hook_add(0x060091ac, english_title_choice);
    sh2_hook_add(0x0603a15c, english_city_caption);
#endif
}

static void set_oubu(bool enabled) {
    if (terra_replay::mode != terra_replay::Mode::Off) {
        host_notify("Replay roster is fixed", "Change the ship lineup outside a recording or playback.");
        return;
    }
    auto key = roster::setting();
    auto previous = g_settings.get("game", key);
    g_settings.set("game", key, enabled ? "true" : "false");
    if (host_settings_save()) roster::set(enabled);
    else {
        g_settings.set("game", key, previous);
        host_notify("Could not save ship selection", "Check write access to the settings file.");
    }
}
