// Host-side QA only. Both diagnostic builds use the reference core's SHA-256.
#pragma once
#include "mednafen/hash/sha256.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static FILE* terra_open_trace(const char* option) {
    const char* path = getenv(option);
    if (!path || !*path) return NULL;
    FILE* file = fopen(path, "wb");
    if (!file) { perror(path); exit(2); }
    // The native debugger can terminate a paused game without flushing stdio.
    setvbuf(file, NULL, _IONBF, 0);
    return file;
}

static void terra_capture_enemy_update(uint32_t tick, const uint8_t* ram, unsigned byte_swap) {
    static FILE *stream, *scores;
    static int opened;
    if (!opened) {
        stream = terra_open_trace("TERRA_BOUNDARY_LOG");
        scores = terra_open_trace("TERRA_SCORE_LOG");
        opened = 1;
    }
    if ((!stream && !scores) || !tick) return;
    uint8_t record[68];
    for (unsigned i = 0; i < 32; ++i) record[i] = ram[(0xe0000 + i) ^ byte_swap];
    if (scores) {
        // Immediately before advancing the counter, the previous update's score is final.
        for (unsigned i = 0; i < 4; ++i) record[32 + i] = (uint8_t)((tick - 1) >> (8 * i));
        for (unsigned i = 0; i < 4; ++i) record[36 + i] = ram[(0xc55b4 + i) ^ byte_swap];
        if (fwrite(record, 40, 1, scores) != 1) { perror("score trace"); exit(2); }
    }
    if (!stream) return;
    uint8_t active[48 * 193];
    size_t length = 0;
    for (unsigned slot = 0; slot < 48; ++slot) {
        unsigned base = 0x87af8 + slot * 192;
        if (!ram[base ^ byte_swap]) continue;
        active[length++] = (uint8_t)slot;
        for (unsigned i = 0; i < 192; ++i) active[length++] = ram[(base + i) ^ byte_swap];
    }
    for (unsigned i = 0; i < 4; ++i) record[32 + i] = (uint8_t)(tick >> (8 * i));
    const sha256_digest digest = sha256(active, length);
    memcpy(record + 36, digest.b, sizeof digest.b);
    if (fwrite(record, sizeof record, 1, stream) != 1) { perror("enemy trace"); exit(2); }
}
