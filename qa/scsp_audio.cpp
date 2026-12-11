// Golden hashes cover both interleaved PCM channels from the Beetle Saturn
// SCSP, after the same 27/32 output scaling as the game's native backend.
#include "sound.h"
#include "audio_mix.h"
#include "state.h"
#include <initializer_list>
#include <cstdio>
#include <cstdlib>

void sat_trace(const char*, ...) {}
static unsigned main_edges, level_changes;
void sound_main_irq() { ++main_edges; }
void sound_irq_changed() { ++level_changes; }
[[noreturn]] void state_fail(const char* reason) {
    std::fprintf(stderr, "SCSP state: %s\n", reason);
    std::abort();
}

namespace {
void reg(unsigned offset, uint16_t value) { scsp_write(offset, value, 2); }

// Timer A and the every-sample interrupt are acknowledged independently by
// the main and sound CPUs. Verify rising edges as well as the pending bits.
void check_interrupts() {
    scsp_reset();
    main_edges = level_changes = 0;
    constexpr unsigned timer = 0x40, sample = 0x400;
    int16_t stereo[2];
    reg(0x428, 0x80);  // Sample interrupt maps to level 4.
    reg(0x41e, sample);
    reg(0x42a, timer);
    reg(0x418, 0xfe);
    scsp_sample(0, 0, stereo);
    scsp_sample(0, 0, stereo);
    if (main_edges != 1 || level_changes != 1 || scsp_cpu_level() != 4) std::exit(1);
    reg(0x422, sample);  // Only the 68000 acknowledges the sample.
    if (scsp_cpu_level() != 0) std::exit(1);
    scsp_sample(0, 0, stereo);
    if (main_edges != 1 || level_changes != 3 || scsp_cpu_level() != 4) std::exit(1);
    reg(0x42e, timer);   // Only the main CPU acknowledges Timer A.
    reg(0x418, 0xff);
    scsp_sample(0, 0, stereo);
    scsp_sample(0, 0, stereo);
    if (main_edges != 2 || level_changes != 3 || (scsp_read(0x42c, 2) & timer) == 0)
        std::exit(1);
}

struct Voice {
    int control = 0x20, pitch = 0, attack = 31, release = 0x81F;
    int level = 0, pan = 0, master = 15, end = 64, lfo = 0;
    bool flat = false;

    void start() const {
        scsp_reset();
        for (int i = 0; i < 256; ++i) {
            uint16_t pcm = flat ? 24000 : ((i * 3911 + 101) % 60001) - 30000;
            g_sound_ram[2 * i] = pcm >> 8;
            g_sound_ram[2 * i + 1] = pcm & 255;
        }
        reg(0x400, 0x200 | master);
        reg(4, 8);
        reg(6, end);
        reg(8, attack);
        reg(10, release);
        reg(12, level);
        reg(16, pitch);
        reg(18, lfo);
        reg(22, 0xe000 | (pan << 8));
        reg(0, 0x1800 | control);
    }
};

struct Capture {
    uint32_t hash = 2166136261u;
    void samples(int count) {
        int16_t stereo[2];
        while (count--) {
            scsp_sample(0, 0, stereo);
            for (uint16_t pcm : stereo) {
                hash = (hash ^ (pcm & 255)) * 16777619u;
                hash = (hash ^ (pcm >> 8)) * 16777619u;
            }
        }
    }
    void check(const char* name, uint32_t expected) {
        if (hash != expected) {
            std::fprintf(stderr, "%s: got %08x, expected %08x\n", name, hash, expected);
            std::exit(1);
        }
        hash = 2166136261u;
    }
};
}

int main() {
    check_interrupts();
    Capture pcm;
    for (int mode = 0; mode < 4; ++mode) {
        for (int pitch : {0, 0x555, 0x7923, 0x6923, 0x1b2f}) {
            Voice v;
            v.control = mode << 5;
            v.pitch = pitch;
            v.start();
            pcm.samples(1300);
        }
    }
    pcm.check("loop direction and pitch", 0xc54d3f3du);
    for (int rate : {0, 1, 8, 11, 14, 18, 22, 27, 30, 31}) {
        Voice v;
        v.flat = true;
        v.attack = (rate << 6) | 31;
        v.release = (3 << 5) | rate;
        v.level = 21;
        v.start();
        pcm.samples(12000);
        reg(0, 0x1020);
        pcm.samples(12000);
    }
    pcm.check("decay and release", 0x26608cd5u);
    for (int pan = 0; pan < 32; ++pan) {
        Voice v;
        v.flat = true;
        v.level = 53;
        v.master = 12;
        v.pan = pan;
        v.start();
        pcm.samples(10);
    }
    pcm.check("stereo pan and master volume", 0x247818e5u);
    for (int shape = 0; shape < 4; ++shape) {
        for (int speed : {0, 12, 29}) {
            for (int depth : {3, 7}) {
                Voice v;
                v.pitch = 0x7a35;
                v.lfo = (speed << 10) | (shape << 8) | (depth << 5) | (shape << 3) | depth;
                v.start();
                pcm.samples(13000);
            }
        }
    }
    pcm.check("pitch and amplitude modulation", 0x16fc556du);
    for (int source : {0xA0, 0x2A0, 0x420, 0x3B0}) {
        Voice v;
        v.control = source;
        v.start();
        pcm.samples(128);
    }
    pcm.check("PCM, noise and inversion", 0xc9f4da3du);
    for (int pitch : {0x8210, 0x77e0}) {
        Voice v;
        v.pitch = pitch;
        v.end = 0x80;
        v.start();
        pcm.samples(2000);
    }
    pcm.check("short waveform and extended pitch", 0x224142f5u);
    for (int bypass : {0x8000, 0}) {
        for (int direct : {0x100, 0}) {
            Voice v;
            v.release = bypass | 31;
            v.level = direct | 63;
            v.start();
            pcm.samples(128);
            reg(0, 0x1020);
            pcm.samples(512);
        }
    }
    pcm.check("direct output, envelope bypass and key off", 0x137b95bdu);

    Voice v;
    v.control = 0x60;
    v.pitch = 0x7923;
    v.lfo = 0x77ff;
    v.start();
    pcm.samples(4000);
    reg(0, 0x1060); // Save with key-off pending, mid-loop and mid-LFO.
    State saved, dsp;
    scsp_state(saved);
    scspdsp_state(dsp);
    Capture uninterrupted;
    uninterrupted.samples(12000);
    scsp_reset();
    saved.loading = dsp.loading = true;
    scsp_state(saved);
    scspdsp_state(dsp);
    Capture restored;
    restored.samples(12000);
    restored.check("save and restore", uninterrupted.hash);

    scsp_reset();
    reg(0x400, 0x20f);
    reg(16 * 32 + 22, 0xff); // External left input to left speaker.
    reg(17 * 32 + 22, 0xef); // External right input to right speaker.
    int16_t stereo[2];
    scsp_sample(16000, -8000, stereo);
    if (stereo[0] != 13500 || stereo[1] != -6750) {
        std::fprintf(stderr, "CD stereo routing: %d %d\n", stereo[0], stereo[1]);
        return 1;
    }
    terra_audio::music = 50;
    terra_audio::effects = 0;
    scsp_sample(16000, -8000, stereo);
    if (stereo[0] != 6750 || stereo[1] != -3375) return 1;

    // Two sustained voices, panned apart. Reassign their sequence players
    // while sounding, as the driver does when it reuses a slot.
    scsp_reset();
    reg(0x400, 0x20f);
    for (int i = 0; i < 64; ++i) {
        g_sound_ram[2 * i] = 0x40;
        g_sound_ram[2 * i + 1] = 0;
    }
    for (int slot = 0; slot < 2; ++slot) {
        reg(slot * 32 + 6, 48);
        reg(slot * 32 + 12, 0x100); // Direct PCM.
        reg(slot * 32 + 22, slot ? 0xef00 : 0xff00);
        reg(slot * 32, 0x1820);
    }
    g_sound_ram[0x8006] = 14;
    g_sound_ram[0x8046] = 2;
    auto check_mix = [&](int music, int effects, int left, int right) {
        terra_audio::music = music;
        terra_audio::effects = effects;
        scsp_sample(0, 0, stereo);
        if (stereo[0] != left || stereo[1] != right) {
            std::fprintf(stderr, "Mix %d/%d: got %d,%d expected %d,%d\n",
                         music, effects, stereo[0], stereo[1], left, right);
            std::exit(1);
        }
    };
    check_mix(100, 100, 13824, 13824);
    check_mix(0, 100, 0, 13824);
    check_mix(100, 0, 13824, 0);
    check_mix(25, 50, 3456, 6912);
    check_mix(0, 0, 0, 0);
    g_sound_ram[0x8006] = 0;
    g_sound_ram[0x8046] = 14;
    check_mix(25, 50, 6912, 3456);
    std::puts("SCSP reference audio, state restoration, CD and independent channel levels passed.");
}
