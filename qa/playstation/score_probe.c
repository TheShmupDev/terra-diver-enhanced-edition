/* Optional SLPS-01172 score replay in the QA executable. All score awards,
   deaths, stage transitions and clear bonuses come from the game. */
#include "psx_capture.h"
#include "psx_direct_memory.h"
#include "psx_memory.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

int terra_original_capture_input(int *p1, int *p2);
static int score_pad = -1;

int psx_capture_input(int *p1, int *p2) {
    int scripted = terra_original_capture_input(p1, p2);
    if (score_pad >= 0 && p1) *p1 = score_pad;
    return scripted;
}

static uint32_t read_word(uint32_t address) {
    uint32_t value;
    if (!psx_peek_word(address, &value)) exit(2);
    return value;
}

int terra_score_vblank(const char *path) {
    static FILE *trace, *controls;
    static unsigned seeded;
    static unsigned next_stage, next_tick, next_pad;
    static int pending, held = 0xdfff;
    /* The final pilot-select input ends at frame 1714. */
    if (psx_capture_frame_index() <= 1714 || read_word(0x800d7194) != 0x3c038005) return 0;
    if (!trace) {
        trace = fopen(path, "w");
        if (!trace) { perror(path); exit(2); }
        const char *script = getenv("TERRA_SCORE_INPUT");
        if (script) {
            controls = fopen(script, "r");
            if (!controls) { perror(script); exit(2); }
            pending = fscanf(controls, "%u %u %x", &next_stage, &next_tick, &next_pad);
        }
    }
    const uint32_t scene = read_word(0x8004e178) & 255;
    const uint32_t stage = read_word(0x8004e180);
    const uint32_t tick = read_word(0x8004e010);
    score_pad = -1;
    if (scene != 6) return 0;
    if (stage < 7) {
        if (tick == 0 && !(seeded & (1u << stage)) && read_word(0x80115d70)) {
            /* Stage and BIOS rand() seeds measured at the first stage entry. */
            psx_host_write_word(0x80115d70, 17947);
            psx_host_write_word(0x80008548, 1176224989);
            seeded |= 1u << stage;
        }
        if (tick >= 64 && read_word(0x8004e038) && !(read_word(0x8004df68) & 255))
            psx_host_write_byte(0x8004df68, 1);
        if (controls && (seeded & (1u << stage))) {
            while (pending == 3 && (next_stage < stage || (next_stage == stage && next_tick <= tick))) {
                if (next_stage == stage) held = (int)next_pad;
                pending = fscanf(controls, "%u %u %x", &next_stage, &next_tick, &next_pad);
            }
            if (pending != 3 && pending != EOF) exit(2);
            score_pad = held;
        }
    }
    if (fprintf(trace, "%u,%u,%u,%u\n", stage, tick, read_word(0x8004e230),
                read_word(0x8004dff0)) < 0) exit(2);
    if (stage == 7 && seeded) {
        if (seeded != 0x7f || fclose(trace)) exit(2);
        return 1;
    }
    return 0;
}
