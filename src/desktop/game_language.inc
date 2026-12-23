#include "stv/enhanced_options.h"
#include "oubu_setting.h"
#include "scoring_fixes.h"

// The two Sega programs select their own English text and art during startup.
#include "oubu_roster.h"
#include "difficulty.inc"
#include <cstring>
#include <iterator>
#include <string_view>

static bool language_pending;
#ifdef TERRA_STV
#include "stv/board.h"
// A slot contains the cartridge's script cursor, font bank and language.
// Finish any message already in progress before selecting another alphabet.
static constexpr uint32_t script_language = 0x0608dbc0;

static void stv_scene_language(SH2Context&, uint32_t) {
    if (!language_pending) return;
    st32(script_language, terra_language::uses_export_script());
    language_pending = false;
}

static void stv_briefing_language(SH2Context& cpu, uint32_t pc) {
    if (!language_pending) return;
    // Stage overlays share the export alphabet. Each overlay selects its own
    // Japanese graphics through the cartridge's usual font loader, 0601147C.
    constexpr unsigned japanese_fonts[] = {0x2b, 0x33, 0x37, 0x2f, 0x3b, 0x3f};
    const unsigned mission = ld32(0x0608db9c);
    if (mission == 7) { // The script dispatcher uploads its own alphabet.
        stv_scene_language(cpu, pc);
        return;
    }
    if (mission < 1 || mission > std::size(japanese_fonts)) return;
    const unsigned message = ld16(cpu.r[14] + 0x70);
    if (!terra_language::uses_export_script() && message > 1) return; // Keep the active bank for multi-part endings.
    const auto saved = cpu;
    cpu.r[4] = terra_language::uses_export_script() ? 0x80 : japanese_fonts[mission - 1] + 2 * message;
    cpu.pr = pc;
    sh2_call(cpu, 0x0601147c);
    const auto budget = cpu.budget;
    cpu = saved;
    cpu.budget = budget;
    stv_scene_language(cpu, pc);
}
#else
static constexpr uint32_t script_language = 0x06090138;

template <size_t N>
static bool read_lettering(const char* path, std::array<uint8_t, N>& data, uint32_t expected) {
    uint32_t fad, size;
    if (!cdrom_find(path, &fad, &size) || size != N) return false;
    uint8_t sector[2352];
    for (size_t at = 0; at < size; at += 2048) {
        if (!cdrom_read(fad + at / 2048, sector)) return false;
        std::copy_n(sector + 16, std::min<size_t>(2048, size - at), data.begin() + at);
    }
    return sh2_crc32(data.data(), size) == expected;
}

// Rev A keeps the packed alphabet in low work RAM. The stage loader reads
// this bank again, even when the decoded letters in VRAM are still correct.
static std::array<uint8_t, 0x4374> packed_english;
static bool load_packed_english() {
    static bool ready;
    if (!ready) ready = read_lettering("SS_A_BET.BIN", packed_english, 0x0f54a478);
    return ready;
}

static void saturn_scene_language(SH2Context&, uint32_t) {
    if (!language_pending) return;
    // The current stage owns the script, character map and the overlapping
    // Japanese graphics. Only replace them when the game starts a new scene.
    const bool english = terra_language::uses_export_script();
    if (english && (!load_packed_english() ||
                    !sh2_mem_write(0x002f8c00, packed_english.data(), packed_english.size()))) {
        sat_note("Could not read the English alphabet. Keeping the saved language.");
        return;
    }
    st32(script_language, english);
    language_pending = false;
}

// Rev A loads the export alphabet during the title sequence. Options and
// stage graphics reuse the same character bank before English text is drawn.
static constexpr unsigned font_base = 0x78000;
static std::array<uint8_t, 0x5800> english_font;
static bool have_english_font;

// A cold save-state load can enter Options or a stage without visiting the
// title. The first four sectors of SS_A_BET.BIN contain the complete alphabet
// prefix in the disc's literal/back-reference format.
static bool ensure_english_font() {
    if (have_english_font) return true;
    constexpr uint32_t expected = 0x478c5bd2;
    const auto* resident = g_vdp2_vram + font_base;
    if (sh2_crc32(resident, english_font.size()) == expected) {
        std::copy_n(resident, english_font.size(), english_font.begin());
        have_english_font = true;
        return true;
    }

    if (!load_packed_english()) return false;
    const auto& packed = packed_english;
    size_t at = 12, out = 0; // Skip the file's six-word header.
    while (out < english_font.size() && at < packed.size()) {
        const unsigned command = packed[at++];
        const size_t count = std::min<size_t>(command & 0x7f, english_font.size() - out);
        if (command & 0x80) {
            if (at == packed.size()) return false;
            const unsigned distance = 1 + packed[at++];
            if (distance > out) return false;
            for (size_t i = 0; i < count; ++i)
                english_font[out + i] = english_font[out + i - distance];
        } else {
            if (count > packed.size() - at) return false;
            std::copy_n(packed.begin() + at, count, english_font.begin() + out);
            at += count;
        }
        out += count;
    }
    have_english_font = out == english_font.size() && sh2_crc32(english_font.data(), out) == expected;
    return have_english_font;
}

static void restore_english_font() {
    if (ld32(script_language) && ensure_english_font())
        std::copy(english_font.begin(), english_font.end(), g_vdp2_vram + font_base);
}

// Older slots can be past the script hook, with the English tile map still
// visible but Continue's graphics in the shared bank. Only repair an active
// letter. Between messages the same memory belongs to the stage.
static void restore_slot_lettering() {
    if (!ld32(script_language)) return;
    const auto map = ld32(0x0608ffe0);
    constexpr unsigned stride = 64, width = 352 / 8, height = 224 / 8;
    if (map < 0x25e00000 || map > 0x25e00000 + font_base - 2 * stride * height) return;
    for (unsigned row = 0; row + 2 < height; ++row) {
        for (unsigned col = 0; col < width; ++col) {
            // Both ink colours share the same three tile rows, 64 tiles apart.
            const auto at = map + 2 * (row * stride + col);
            const auto tile = ld16(at);
            const auto glyph = tile & 0xefff;
            if (glyph > 0xec00 && glyph + 2 * stride < 0xeec0 &&
                ld16(at + 2 * stride) == tile + stride && ld16(at + 4 * stride) == tile + 2 * stride) {
                restore_english_font();
                return;
            }
        }
    }
}

static void saturn_briefing_font(SH2Context& cpu, uint32_t) {
    // Continue replaces the font even after the boss announcement (1).
    // Stage 6 also sends Zodian's two outcomes (2/3) and the Gambiter 2
    // warning (4) through this selector, before the mission result.
    const auto message = ld16(cpu.r[14] + 0x70);
    const auto mission = ld32(0x06090118);
    if (message == 1 || (message >= 2 && message <= 4 && mission == 6))
        restore_english_font();

    // Only Stage 1 preloads the Japanese intro at pilot selection. Starting
    // Practise from a slot skips that screen and can leave another alphabet.
    if (message == 0 && mission == 1 && !ld32(script_language)) {
        constexpr uint32_t expected = 0x930ba91b;
        auto* resident = g_vdp2_vram + font_base;
        static std::array<uint8_t, 0x5d40> intro;
        if (sh2_crc32(resident, intro.size()) == expected) return;
        if (read_lettering("STG_B/ST1MAE.CGB", intro, expected))
            std::copy(intro.begin(), intro.end(), resident);
        else
            sat_note("Could not read the Stage 1 Japanese briefing from the Saturn disc.");
    }
}

static void english_title_choice(SH2Context&, uint32_t) {
    constexpr unsigned stride = 64, tile_bytes = 32;
    if (!ensure_english_font()) return;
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
                const auto source = 0x4000 + (y * stride + first_tile[ch - 'A']) * tile_bytes;
                std::copy_n(english_font.data() + source, width(ch) * tile_bytes, g_vdp2_vram + font_base + source);
                for (int column = 0; column < width(ch); ++column)
                    st16(at + 2 * column, glyph + 64 * y + column);
            }
        }
        x += width(ch);
    }
}

static void english_city_caption(SH2Context& cpu, uint32_t) {
    if (!ld32(script_language)) return;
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

static void restore_slot_language() {
    language_pending = ld32(script_language) != unsigned(terra_language::uses_export_script());
#ifndef TERRA_STV
    restore_slot_lettering();
#endif
}

// Keep the saved boot preference separate from the language forced by a replay.
static terra_language::Mode boot_language;
static bool boot_scoring_fixed;

static void load_game_language(const Settings& settings) {
    using namespace terra_replay;
    load_gameplay_speed(settings);
    terra_difficulty::load(settings);
    auto rule = [&](terra_replay::Rule bit, const char* key) {
        return mode == Mode::Play ? bool(tape.rules & bit) : settings.flag("game", key);
    };
    const auto scoring = terra_scoring::configured(settings);
    const auto raw_scoring = settings.get("game", terra_scoring::key);
    // Keep the low-level headless raw-board path stock for reference runs that
    // do not opt into the product profile. User-facing boots use the aggregate.
#ifdef TERRA_STV
    const bool use_profile = !g_cfg.headless || enhanced::unified_arcade ||
                             enhanced::active || raw_scoring == "true" || raw_scoring == "false";
#else
    const bool use_profile = true;
    (void)raw_scoring;
#endif
    const uint8_t mask = mode == Mode::Play ? (tape.rules & saturn_fix_rules)
                                           : (use_profile && scoring.fixed ? saturn_fix_rules : 0);
    enhanced::single_step = bool(mask & BonusStep);
    enhanced::cap_bonus = bool(mask & BonusCap);
    enhanced::extend_stock = bool(mask & BombStock);
    boot_scoring_fixed = mask == saturn_fix_rules;
    sat_note("Bomb scoring rules: %s (%u)", boot_scoring_fixed ? "Fixed" :
             mask ? "Legacy replay (partial)" : "Original", unsigned(mask));
    roster::set(mode == Mode::Play ? tape.four_ships :
        terra_oubu::from_settings(settings.get("game", terra_oubu::key), settings.get("game", "saturn_oubu"),
                                  settings.get("game", "arcade_oubu"), settings.get("game", "enhanced_oubu")));
    if (practise::launch_requested) {
        practise::launch_requested = false;
        if (!practise::start(practise::options))
            throw std::runtime_error("Practise setup unavailable. Check the ship and bomb scoring settings.");
    }
    if (mode == Mode::Record) tape.four_ships = roster::enabled;
    language_pending = false;
    boot_language = terra_language::from_setting(settings.get("game", "language"));
    terra_language::active = boot_language;
    if (mode == Mode::Record) tape.english = terra_language::uses_export_script();
    // Replays store the guest's script. For an English replay, use the
    // viewer's preferred English presentation (legacy English defaults to Full).
    if (mode == Mode::Play) {
        if (!tape.english) terra_language::active = terra_language::Japanese;
        else if (!terra_language::uses_export_script()) terra_language::active = terra_language::Full;
    }
    // Set the Japanese/export text selector just before the game stores it.
    // The console region and cabinet configuration still come from the media.
#ifdef TERRA_STV
    const bool legacy_media = enhanced::active && !enhanced::unified_arcade;
    if (mode != Mode::Play) enhanced::active = mask != 0;
    stv_media(rule(SaturnMusic, enhanced::setting_key(enhanced::soundtrack, legacy_media)),
              rule(SaturnBullets, enhanced::setting_key(enhanced::options[4], legacy_media)));
    if (mode == Mode::Play && (tape.rules & SaturnBullets) && !enhanced::saturn_bullets)
        throw std::runtime_error("This Enhanced replay needs the imported Saturn data track.");
    if (mode == Mode::Record) {
        tape.enhanced = enhanced::active;
        tape.rules = (enhanced::single_step ? BonusStep : 0) | (enhanced::cap_bonus ? BonusCap : 0) |
                     (enhanced::extend_stock ? BombStock : 0) | (enhanced::saturn_music ? SaturnMusic : 0) |
                     (enhanced::saturn_bullets ? SaturnBullets : 0);
    }
    enhanced::quick_boot = settings.flag("game", "arcade_quick_boot") && !g_cfg.headless &&
        !g_cfg.resume && g_cfg.state_in.empty() && g_cfg.sync < 0 && mode == Mode::Off;
    sh2_hook_add(0x06005b48, stv_scene_language);    // Next front-end scene.
    sh2_hook_add(0x06012362, stv_scene_language);    // Next stage load.
    sh2_hook_add(0x06033b54, stv_briefing_language); // A new announcement in the saved stage.
    if (terra_language::uses_export_script()) sh2_hook_set(0x06005870, 2, 1);
#else
    if (mode == Mode::Record) tape.rules = mask;
    saturn_loading::enabled = settings.flag("game", "saturn_fast_loading");
    if (terra_language::uses_export_script()) sh2_hook_set(0x06007834, 3, 1);
    sh2_hook_add(0x06007aa0, saturn_scene_language); // Front-end scene dispatch.
    sh2_hook_add(0x060141ea, saturn_scene_language); // Stage load, including Practise.
    // A Japanese boot can resume an English stage and vice versa. The text
    // hooks follow the running script until the stage is finished.
    if (terra_language::active == terra_language::Full) sh2_hook_add(0x060091ac, english_title_choice);
    sh2_hook_add(0x06037664, saturn_briefing_font);
    sh2_hook_add(0x0603a15c, english_city_caption);
    // Continue replaces the alphabet. Restore it when the English result
    // script reads the mission number, before it branches by stage and outcome.
    sh2_hook_add(0x0603b1f0, [](SH2Context&, uint32_t) { restore_english_font(); });
#endif
}

static void set_oubu(bool enabled) {
    if (terra_replay::mode != terra_replay::Mode::Off) {
        host_notify("Replay roster is fixed", "Change the ship lineup outside a recording or playback.");
        return;
    }
    const auto* key = terra_oubu::key;
    auto previous = g_settings.get("game", key);
    g_settings.set("game", key, enabled ? "true" : "false");
    if (host_settings_save()) roster::set(enabled);
    else {
        g_settings.set("game", key, previous);
        host_notify("Could not save ship selection", "Check write access to the settings file.");
    }
}
