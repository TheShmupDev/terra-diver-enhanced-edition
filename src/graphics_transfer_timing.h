#pragma once

#include "saturn/sh2.h"
#include "combat_timing.h"
#include "cd_command_timing.h"
#include "saturn_sprite_clock.h"
#include "saturn_timing.h"

void saturn_check_load_dma(SH2Context& cpu);

namespace p_soq {
extern bool saturn_load_timing;
}

namespace terra_timing {

// Compressed sprite and tile uploads share the SH-2 with the video hardware.
// Costs are in quarter clocks. The accumulator retains fractional poll costs
// for the duration of one decoder call, including its delay-slot instructions.
struct GraphicsTransfer {
    bool timed;
    unsigned memory_clocks;
    unsigned input_clocks;
    unsigned poll_threshold;
    bool stage_load = false;
    unsigned accumulated = 0;
    uint32_t previous_read_line = ~0u;

    unsigned branch_clocks(bool taken) const {
        return stage_load ? (taken ? 12u : 4u) : 8u;
    }

    unsigned cached_read_clocks(uint32_t address, unsigned miss_clocks) {
        // Sequential literal and back-reference reads on one SH-2 cache line hit
        // after its first fetch. A decoder call starts with no assumed hit.
        const uint32_t line = address >> 4;
        const bool hit = stage_load && line == previous_read_line;
        previous_read_line = line;
        return hit ? 4u : miss_clocks;
    }

    void advance(SH2Context& cpu, unsigned cost) {
        if (!timed)
            return;
        accumulated += cost * 5;
        while (accumulated >= poll_threshold) {
            accumulated -= poll_threshold;
            SH2_POLL(cpu);
        }
    }
};

// Stage 6 streams disc tiles and Zodian's sprite patterns on DMA level 0.
// Let the current disc transfer finish before programming the sprite copy.
// Otherwise the next display-list update can replace the pending request.
inline void wait_for_sprite_dma(SH2Context& cpu) {
    if (cpu.r[5] != 0x060951a4 || (cpu.r[4] & 0x1ff80000u) != 0x05c00000u ||
        ld32(0x06090114) != 5)
        return;
    while (ld32(0x25fe007c) & 0x10) SH2_POLL(cpu);
}

inline bool menu_overlay_loaded() {
    // The menu, training and ending share STG_E. Combat stages reuse its address.
    return ld32(0x060E0000u) == 0x2FE62FD6u && ld32(0x060E0004u) == 0x2FC62FB6u;
}

// Combat stages and the game-over sprite list load in 352-dot mode. A 400 ns scheduler slot spans
// 11.455 SH-2 clocks, or 229 units in the decoder's fifths of a quarter clock.
inline constexpr unsigned stage_load_poll_threshold = 229;

inline bool loading_combat_stage() {
    // Rev A scene 6, state 1 decodes the new stage's assets before state 2
    // can start its first playable update.
    return p_soq::saturn_load_timing && ld16(0x0608FFB8u) == 0x0601u;
}

inline bool loading_initials() {
    return disc_timing() && p_soq::saturn_load_timing && ld16(0x0608ffb8u) == 0x0c00;
}

class StageFileTiming {
    CombatLoop issue;
    bool previous = terra_cd::timed_access;

  public:
    explicit StageFileTiming(const SH2Context& cpu) {
        const uint16_t scene = ld16(0x0608ffb8u);
        // After a clear STG_E is already resident. The extra combat-bank
        // file service applies only when the player ran out of lives.
        const bool after_game_over = loading_initials() && !menu_overlay_loaded();
        if (!cpu.cpu && p_soq::saturn_load_timing &&
            (previous || scene == 0x0601 || scene == 0x0606 || after_game_over)) {
            issue.select(cpu, true);
            terra_cd::timed_access = true;
        }
    }
    ~StageFileTiming() { terra_cd::timed_access = previous; }
};

inline GraphicsTransfer sprite_transfer(const SH2Context& cpu) {
    const uint32_t return_pc = cpu.pr;
    const uint32_t stack = cpu.r[15];
    const bool sprite_list_format = return_pc == 0x0600DB94u || return_pc == 0x0600DC10u ||
                                    return_pc == 0x0600DC3Au || return_pc == 0x0600DC60u;
    const bool loading_sprite_list =
        p_soq::saturn_load_timing && sprite_list_format && ld32(stack + 8) == 0x0600DD78u;
    // Continue-screen tiles and the post-game initials load while a combat bank is resident.
    const bool continue_tiles =
        p_soq::saturn_load_timing && return_pc == 0x060118ECu && ld32(stack + 8) == 0x06023714u;
    const bool stage_load = loading_combat_stage();
    const bool game_over_sprites = loading_sprite_list && return_pc == 0x0600DC60u &&
                                   ld32(stack + 40) == 0x0600DDC6u && ld32(stack + 64) == 0x06014872u;
    const bool timed = continue_tiles || stage_load || game_over_sprites ||
                       (loading_sprite_list && menu_overlay_loaded());
    // The pilot portraits and game-over list use the same compressed
    // low-RAM sprite decoder as the stages. Leave the menu tiles on their
    // separate transfer clock so subsequent loads retain their phase.
    const bool pilot_sprites = loading_sprite_list && disc_timing() && ld16(0x0608ffb8u) == 0x0b00;
    const unsigned poll_threshold = stage_load || game_over_sprites || pilot_sprites
                                        ? stage_load_poll_threshold : 220u;
    return {timed, continue_tiles ? 8u : 16u, 20, poll_threshold,
            stage_load || pilot_sprites || (game_over_sprites && disc_timing())};
}

inline GraphicsTransfer tile_transfer(const SH2Context& cpu) {
    const uint32_t return_pc = cpu.pr;
    const uint32_t stack = cpu.r[15];
    const bool upload = p_soq::saturn_load_timing &&
                        (return_pc == 0x060117EEu || return_pc == 0x060119FEu || return_pc == 0x06051A04u);
    // The blocking upload saves the calling routine's return address on the stack.
    const uint32_t caller = upload && return_pc == 0x060117EEu ? ld32(stack) : 0;
    const bool ranking = caller == 0x0600B34Cu || caller == 0x0600B350u || caller == 0x0600B35Cu;
    const bool title_image = upload && return_pc == 0x060119FEu && ld32(stack + 4) == 0x06008804u;
    const bool timed = upload && (ranking || title_image || menu_overlay_loaded());
    const bool stage_load = loading_combat_stage();
    if (!timed && stage_load)
        return {true, 16, 20, stage_load_poll_threshold, true};

    // Options expands the background directly into uncached VDP2 RAM.
    // Back-references cross the video bus along with the writes. The
    // effective 35-clock cost is calibrated against the Rev A transition.
    if (timed && disc_timing() && ld16(0x0608ffb8u) == 0x1000 &&
        (cpu.r[4] & 0xfff00000u) == 0x45e00000u)
        return {true, 35 * 4, 20, stage_load_poll_threshold};

    // The training map and credit slides use a two-pass tile upload. The first
    // slide comes through the shared image dispatcher. The demo has its own ranking caller.
    const bool first_slide = caller == 0x06024F42u && ld32(stack + 24) == 0x0605D6D2u;
    const bool map_tiles =
        (first_slide || caller == 0x060E1532u || caller == 0x060E7F98u) && menu_overlay_loaded();
    const bool attract_ranking = ranking && ld32(stack + 32) == 0x0600BFA8u;
    const bool menu_tiles = map_tiles || attract_ranking || (ranking && menu_overlay_loaded());
    // The ending decodes each slide before starting its display timer. The
    // ranking follows a separate upload path when the last slide finishes.
    const bool credit_slide = (first_slide || caller == 0x060E1532u) && menu_overlay_loaded();
    const unsigned poll_threshold = credit_slide ? 231 : (ranking && menu_overlay_loaded()) ? 224 : 220;
    // The unattended list uses the demo's tile transfer path. Its three
    // uploads complete one refresh earlier than a menu-speed transfer.
    const unsigned memory_clocks = attract_ranking ? 6u : menu_tiles ? 8u : ranking ? 9u : 16u;
    return {timed, memory_clocks, menu_tiles ? 12u : 20u, stage_load ? stage_load_poll_threshold : poll_threshold, stage_load};
}

} // namespace terra_timing
