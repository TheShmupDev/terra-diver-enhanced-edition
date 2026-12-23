#include "stv/enhanced_options.h"
#include "oubu_setting.h"
#include "scoring_fixes.h"

// The two Sega programs select their own English text and art during startup.
#include "oubu_roster.h"
#include "difficulty.inc"
#include <cstring>
#include <iterator>
#include <string_view>
#ifdef TERRA_STV
#include "stv/board.h"
// A slot contains the cartridge's script cursor, font bank and language.
// Finish any message already in progress before selecting another alphabet.
static constexpr uint32_t stv_language = 0x0608dbc0;
static bool stv_language_pending;

static void stv_scene_language(SH2Context&, uint32_t) {
    if (!stv_language_pending) return;
    st32(stv_language, terra_language::uses_export_script());
    stv_language_pending = false;
}

static void stv_briefing_language(SH2Context& cpu, uint32_t pc) {
    if (!stv_language_pending) return;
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
// Rev A loads the export alphabet during the title sequence. Options and
// stage graphics reuse the same character bank before English text is drawn.
static constexpr unsigned english_font_base = 0x78000;
static std::array<uint8_t, 0x5800> english_font;
static bool have_english_font;

// A cold save-state load can enter Options or a stage without visiting the
// title. The first four sectors of SS_A_BET.BIN contain the complete alphabet
// prefix in the disc's literal/back-reference format.
static bool ensure_english_font() {
    if (have_english_font) return true;
    constexpr uint32_t expected = 0x478c5bd2;
    const auto* resident = g_vdp2_vram + english_font_base;
    if (sh2_crc32(resident, english_font.size()) == expected) {
        std::copy_n(resident, english_font.size(), english_font.begin());
        have_english_font = true;
        return true;
    }

    uint32_t fad, size;
    std::array<uint8_t, 4 * 2048> packed;
    if (!cdrom_find("SS_A_BET.BIN", &fad, &size) || size < packed.size()) return false;
    uint8_t sector[2352];
    for (size_t at = 0; at < packed.size(); at += 2048) {
        if (!cdrom_read(fad + at / 2048, sector)) return false;
        std::copy_n(sector + 16, 2048, packed.begin() + at);
    }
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

static void restore_english_font(SH2Context&, uint32_t) {
    if (ensure_english_font())
        std::copy(english_font.begin(), english_font.end(), g_vdp2_vram + english_font_base);
}

static void english_briefing_font(SH2Context& cpu, uint32_t pc) {
    // Continue replaces the font even after the boss announcement (1).
    // Stage 6 also sends Zodian's two outcomes (2/3) and the Gambiter 2
    // warning (4) through this selector, before the mission result.
    const auto message = ld16(cpu.r[14] + 0x70);
    if (message == 1 || (message >= 2 && message <= 4 && ld32(0x06090118) == 6))
        restore_english_font(cpu, pc);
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
                std::copy_n(english_font.data() + source, width(ch) * tile_bytes, g_vdp2_vram + english_font_base + source);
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
    if (!terra_language::uses_export_script()) return;
    sh2_hook_set(0x06007834, 3, 1);
    if (terra_language::active == terra_language::Full) sh2_hook_add(0x060091ac, english_title_choice);
    sh2_hook_add(0x06037664, english_briefing_font);
    sh2_hook_add(0x0603a15c, english_city_caption);
    // Continue replaces the alphabet. Restore it when the English result
    // script reads the mission number, before it branches by stage and outcome.
    sh2_hook_add(0x0603b1f0, restore_english_font);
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
