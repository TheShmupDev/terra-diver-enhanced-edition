/* Runs only in the QA binary. Controlled cases execute after its last captured
   VBlank, on disposable state, with the game's real overlay resident. */
#include "cpu_state.h"
#include "psx_capture.h"
#include "psx_direct_memory.h"
#include "psx_memory.h"
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>

int terra_original_capture_vblank(void);
int terra_score_vblank(const char *path);
int psx_overlay_dispatch(CPUState *cpu, uint32_t addr);

static uint32_t peek(uint32_t address) {
    uint32_t value;
    if (!psx_peek_word(address, &value)) exit(2);
    return value;
}

static void call_game_routine(uint32_t address, const uint32_t args[4]) {
    CPUState cpu = {0};
    cpu.read_word = psx_read_word;
    cpu.read_half = psx_read_half;
    cpu.read_byte = psx_read_byte;
    cpu.write_word = psx_write_word;
    cpu.write_half = psx_write_half;
    cpu.write_byte = psx_write_byte;
    const uint32_t return_pc = 0x801fd000;
    cpu.pc = address;
    for (unsigned i = 0; i < 4; ++i) cpu.gpr[4 + i] = args[i];
    cpu.gpr[29] = 0x801fe000;
    cpu.gpr[31] = return_pc;
    for (int hops = 0; hops < 100; ++hops) {
        if (!psx_overlay_dispatch(&cpu, cpu.pc)) break;
        if (cpu.pc == return_pc) return;
    }
    fprintf(stderr, "Gameplay routine %08x did not return through native dispatch (PC %08x)\n",
            address, cpu.pc);
    exit(2);
}

static void check_cases(const char *path, const char *label) {
    FILE *input = fopen(path, "r");
    if (!input) { perror(path); exit(2); }
    unsigned cases = 0, checks = 0, address, value;
    uint32_t args[4] = {0};
    char line[128], op;
    while (fgets(line, sizeof(line), input)) {
        if (sscanf(line, " %c %x %x", &op, &address, &value) != 3) exit(2);
        switch (op) {
        case 'T': ++cases; break;
        case 'W': psx_host_write_word(address, value); break;
        case 'B': psx_host_write_byte(address, value); break;
        case 'A':
            if (address >= 4) exit(2);
            args[address] = value;
            break;
        case 'C': call_game_routine(address, args); break;
        case 'R': {
            uint32_t actual = peek(address);
            if (actual != value) {
                fprintf(stderr, "%s case %u at %08x: expected %u, got %u\n", label, cases, address, value, actual);
                exit(1);
            }
            ++checks;
            break;
        }
        default: exit(2);
        }
    }
    if (ferror(input) || !cases || !checks) exit(2);
    fclose(input);
    printf("PlayStation %s: %u cases, %u matching reads\n", label, cases, checks);
}

int psx_capture_vblank(void) {
    int done = terra_original_capture_vblank();
    if (!psx_capture_active()) return done;
    const char *scores = getenv("TERRA_SCORE_CSV");
    if (scores && terra_score_vblank(scores)) done = 1;
    const char *path = getenv("TERRA_RANK_CSV");
    if (path) {
        static FILE *trace;
        static unsigned replay_stage;
        /* Seeds at the seven pilot entries in the original last-loss replays.
           The BIOS advances rand during loading, before the first game tick. */
        static const uint32_t seeds[7][2] = {
            {17947, 1176224989u}, {1516, 99405071u}, {30714, 2012880415u},
            {7274, 2624195375u}, {23837, 1562219583u}, {31157, 4189436239u},
            {6035, 395541087u}
        };
        if (!trace) {
            trace = fopen(path, "w");
            if (!trace) { perror(path); exit(2); }
            const char *stage = getenv("TERRA_RANK_REPLAY_STAGE");
            if (stage) {
                replay_stage = (unsigned)atoi(stage);
                if (replay_stage < 1 || replay_stage > 7) exit(2);
            }
        }
        if (replay_stage && psx_capture_frame_index() > 2150 &&
            peek(0x800d7194) == 0x3c038005 && (peek(0x8004e178) & 255) == 6 &&
            peek(0x8004e180) == replay_stage - 1 && !peek(0x8004e010) && peek(0x80115d70)) {
            psx_host_write_word(0x80115d70, seeds[replay_stage - 1][0]);
            psx_host_write_word(0x80008548, seeds[replay_stage - 1][1]);
            replay_stage = 0;
        }
        /* SLPS-01172: overlay signature, scene, stage, difficulty, secondary
           table index, game tick, timer, accumulated/base/power/final rank,
           both players' power bytes and active flags, gameplay RNG,
           and the bundled OpenBIOS rand() state. */
        const uint32_t fields[] = {0x800d7194, 0x8004e178, 0x8004e180, 0x8004e2c8,
            0x8004e1a4, 0x8004e010, 0x8004e19c, 0x8004e1e0, 0x8004e268,
            0x8004e0e0, 0x8004e26c, 0x8004e018, 0x8004e038, 0x80115d70, 0x80008548};
        fprintf(trace, "%" PRIu64, psx_capture_frame_index());
        for (size_t i = 0; i < sizeof(fields) / sizeof(fields[0]); ++i)
            fprintf(trace, ",%u", peek(fields[i]));
        fputc('\n', trace);
    }
    const char *cases = getenv("TERRA_RANK_CASES");
    if (done && cases) check_cases(cases, "rank");
    const char *awards = getenv("TERRA_SCORE_CASES");
    if (done && awards) check_cases(awards, "score");
    return done;
}
