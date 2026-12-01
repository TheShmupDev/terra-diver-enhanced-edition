// Exercise the CD block through its SH-2 command registers with a controlled clock.
#include "saturn.h"
#include "state.h"
#include "cd_copy_timing.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <utility>

SaturnConfig g_cfg;
static uint64_t now;
static unsigned sectors;

uint64_t sat_now() { return now; }
uint64_t onchip_phi_ns(uint64_t clocks) { return clocks * 61000000000ull / 1746818182u; }
void sat_trace(const char*, ...) {}
void sat_note(const char*, ...) {}
[[noreturn]] void sat_fatal(const char*, ...) { std::abort(); }
[[noreturn]] void state_fail(const char*) { std::abort(); }
uint32_t cdrom_leadout() { return 5000; }
constexpr unsigned audio_start = 4000;
bool cdrom_is_audio(uint32_t fad) { return fad >= audio_start; }
int cdrom_tracks(CdTrack* out, int capacity) {
    if (capacity) out[0] = {150, 0x41};
    return 1;
}
bool cdrom_read(uint32_t fad, uint8_t* raw) {
    if (cdrom_is_audio(fad)) {
        for (unsigned frame = 0; frame < 588; ++frame) {
            const uint16_t left = (fad - audio_start) * 588 + frame + 1;
            const uint16_t right = -left;
            raw[4 * frame] = left & 255;
            raw[4 * frame + 1] = left >> 8;
            raw[4 * frame + 2] = right & 255;
            raw[4 * frame + 3] = right >> 8;
        }
        ++sectors;
        return true;
    }
    std::memset(raw, 0, 2352);
    raw[15] = 1;
    ++sectors;
    return true;
}

static void check(bool ok, const char* message) {
    if (!ok) {
        std::fprintf(stderr, "%s\n", message);
        std::exit(1);
    }
}

static unsigned command(unsigned cr1, unsigned cr2 = 0, unsigned cr3 = 0, unsigned cr4 = 0) {
    cd_write(0x90018, cr1, 2);
    cd_write(0x9001c, cr2, 2);
    cd_write(0x90020, cr3, 2);
    cd_write(0x90024, cr4, 2);
    const unsigned status = cd_read(0x90018, 2) >> 8;
    cd_read(0x90024, 2);
    return status;
}

static void advance(uint64_t t) { now = t; cd_tick(); }

constexpr uint64_t sector_ns = 1000000000ull / 150;
constexpr uint64_t check_ns = 17712ull * 1000000000 / (44100 * 256);

static void positioned_seek() {
    now = 0;
    sectors = 0;
    cd_init();
    cd_write(0x90008, 0, 2);
    command(0x1180, 400);
    const uint64_t landing = cd_seek_ns(150, 400, 150, nullptr);
    advance(landing);
    check(command(0) == 4, "positioned seek completed before reading subcode");
    advance(landing + check_ns);
    check(command(0) == 0, "empty play range must be BUSY until the next sector check");
    cd_write(0x90008, 0, 2);
    advance(landing + check_ns + sector_ns);
    const unsigned irq = cd_read(0x90008, 2);
    check(command(0) == 1 && (irq & 0x400), "positioned PAUSE must publish a periodic report");
    check(!sectors && !(irq & 0x10), "a positioned seek must not deliver sectors or raise PEND");
}

static void play(unsigned count, uint64_t first_poll_delay = 0) {
    now = 0;
    sectors = 0;
    cd_init();
    cd_write(0x90008, 0, 2);
    command(0x1080, 400, 0x80, count);
    const uint64_t start = cd_seek_ns(150, 400, 150, nullptr);
    advance(start + first_poll_delay);
    check(command(0) == 4, "SEEK report before first delivery");
    advance(start + 6666667);
    check(sectors == 1 && command(0) == 4, "first sector available while position still reports SEEK");
    advance(start + 6666667 + check_ns);
    check(command(0) == (count == 1 ? 0u : 3u), "subcode check must report BUSY or PLAY");
    const uint64_t end = start + count * 1000000000ull / 150 + check_ns;
    advance(end + 1);
    check(sectors == count && command(0) == 0, "last sector must settle in BUSY");
    advance(end + 13333333ull - 1);
    check(!(cd_read(0x90008, 2) & 0x10), "PEND arrived before PAUSE");
    advance(end + 13333333ull + 1);
    check(command(0) == 1 && (cd_read(0x90008, 2) & 0x10), "PAUSE and PEND must coincide");
}

static void selector_reports() {
    now = 0;
    cd_init();
    command(0x1080, 400, 0x80, 3);
    check(cd_read(0x90024, 2) == 150, "Play acknowledgement must identify the position before seeking");
    advance(cd_seek_ns(150, 400, 150, nullptr) + sector_ns + check_ns + 1);
    // At the first subcode check, one sector is buffered and the pickup
    // reports data track 1, index 1, FAD 401. Reading a command result does
    // not advance the fake clock or change the pickup's position.
    const unsigned commands[] = {0x3000, 0x4000, 0x4200, 0x4400, 0x4600,
                                 0x5200, 0x6000, 0x6100, 0x0600, 0x6200, 0x4800};
    for (unsigned cmd : commands) {
        command(cmd, 0, 0, 1);
        if (cmd == 0x0600) continue;  // End Transfer returns the word count.
        check(cd_read(0x90018, 2) == (cmd == 0x6100 ? 0x4380u : 0x0380u), "command status and data-track bit");
        check(cd_read(0x9001c, 2) == 0x4101 && cd_read(0x90020, 2) == 0x0100 &&
              cd_read(0x90024, 2) == 401, "command must return the pickup position");
        if (cmd == 0x6100) {
            check(command(0) == 3, "Get Status must return PLAY during a data transfer");
            check(cd_read(0x90008, 2) & 2, "reading status must preserve data readiness");
        }
    }
}

static unsigned end_transfer_count() {
    command(0x0600);
    return (cd_read(0x90018, 2) & 0xffu) << 16 | cd_read(0x9001c, 2);
}

static void fifo_counts() {
    play(3);
    command(0x6100, 0, 0, 1);
    check(end_transfer_count() == 5, "Get Sector must prefetch five halfwords");

    command(0x6100, 0, 0, 1);
    for (unsigned i = 0; i < 0x310 / 2; ++i) cd_read(0x98000, 4);
    check(end_transfer_count() == 0x315, "partial Stage 3 file sector must include unread FIFO words");

    command(0x6300, 0, 0, 2);
    for (unsigned i = 0; i < 0x401; ++i) cd_read(0x98000, 2);
    check(end_transfer_count() == 0x406, "prefetch must continue into the second sector");

    command(0x6100, 0, 0, 1);
    for (unsigned i = 0; i < 0x402; ++i) cd_read(0x98000, 2);
    check(end_transfer_count() == 0x400, "sector transfer count exceeded the selected data");
    cd_read(0x98000, 2);
    check(end_transfer_count() == 0xffffff, "idle data reads must leave End Data Transfer inactive");

    command(0x0200);
    cd_read(0x98000, 4);
    check(end_transfer_count() == 2, "table-of-contents reads must count only fetched words");
}

static void timed_command() {
    now = 0;
    cd_init();
    cd_write(0x90008, 0, 2);
    terra_cd::timed_access = true;
    command(0x5000);  // Buffer size
    terra_cd::timed_access = false;
    cd_write(0x90018, 0x5100, 2); // Stage the next command without issuing it.
    State saved;
    cddrive_state(saved);
    advance(7440);
    check(!(cd_read(0x90008, 2) & 1), "command finished before 84 CD clocks");
    advance(7441);
    check((cd_read(0x90008, 2) & 1) && cd_read(0x9001c, 2) == 200, "latched buffer-size command");
    now = 7000;
    cd_init();
    cd_write(0x90008, 0, 2);
    saved.loading = true;
    saved.pos = 0;
    cddrive_state(saved);
    advance(7441);
    check((cd_read(0x90008, 2) & 1) && cd_read(0x9001c, 2) == 200, "restored command and deadline");
}

static void selector_completion() {
    check(terra_timing::cd_register_clocks(0x05890018, 2, true) == 16 &&
          terra_timing::cd_register_clocks(0x05890018, 2, false) == 8 &&
          terra_timing::cd_register_clocks(0x05890018, 4, false) == 16, "CD command-register bus width");
    check(terra_timing::cd_register_clocks(0x05fe0000, 4, true) == 8 &&
          terra_timing::cd_register_clocks(0x05fe0000, 4, false) == 4 &&
          terra_timing::cd_register_clocks(0x05818000, 4, true) == 0, "SCU register and CD FIFO timing");
    constexpr uint64_t response = 7441;  // 84 CD clocks, rounded up to nanoseconds
    constexpr uint64_t selected = response + 8504;  // another 96 CD clocks
    constexpr unsigned cmok = 1, esel = 0x40;
    now = 0;
    cd_init();
    cd_write(0x90008, 0, 2);
    terra_cd::timed_access = true;
    command(0x3000);
    advance(response);
    check((cd_read(0x90008, 2) & (cmok | esel)) == cmok, "selector work finished with the command response");
    cd_write(0x90008, 0, 2);
    command(0x5000);
    terra_cd::timed_access = false;
    State saved;
    cddrive_state(saved);
    advance(selected - 1);
    check(!(cd_read(0x90008, 2) & (cmok | esel)), "next response or selector interrupt arrived early");
    advance(selected);
    check((cd_read(0x90008, 2) & (cmok | esel)) == esel, "selector completion interrupted the next command");
    advance(selected + response);
    check((cd_read(0x90008, 2) & (cmok | esel)) == (cmok | esel), "missing queued response");

    now = response;
    cd_init();
    cd_write(0x90008, 0, 2);
    saved.loading = true;
    saved.pos = 0;
    cddrive_state(saved);
    advance(selected + response + 1000);
    check((cd_read(0x90008, 2) & (cmok | esel)) == (cmok | esel) && cd_read(0x9001c, 2) == 200,
          "late polling lost restored selector work or the queued buffer-size response");
}

static void stereo_audio(bool accurate) {
    g_cfg.accurate_drive = accurate;
    now = 0;
    sectors = 0;
    cd_init();
    command(0x1080, audio_start, 0x80, 2);
    const uint64_t landing = accurate ? cd_seek_ns(150, audio_start, 75, nullptr) : 0;
    int16_t sample[2];
    cd_audio_sample(sample);
    check(!sample[0] && !sample[1], "audio before first sector");
    for (unsigned sector = 0; sector < 2; ++sector) {
        advance(landing + (sector + 1) * 1000000000ull / 75 + 1);
        check(sectors == sector + 1, "CD-DA must deliver 75 sectors per second");
        for (int frame = 0; frame < 588; ++frame) {
            cd_audio_sample(sample);
            const int expected = sector * 588 + frame + 1;
            check(sample[0] == expected && sample[1] == -expected, "CD-DA stereo sample or sector boundary");
        }
    }
    advance(landing + 100000000);
    cd_audio_sample(sample);
    check(!sample[0] && !sample[1], "audio after end of play range");
}

static void cpu_fifo_copy() {
    cd_init();
    State older;
    cdpos_state(older);
    {
        terra_cd::TimedRequest request(true);
        for (auto [destination, clocks] : {std::pair{0x00200000u, 33u}, {0x25a10000u, 32u}, {0x06080000u, 24u}}) {
            terra_cd::copy_remainder = 0;
            unsigned units = 0;
            for (unsigned i = 0; i < 512; ++i)
                units += terra_timing::cd_fifo_copy_units(0x25818000u, destination + 4 * i, 12);
            const auto total = 512 * onchip_phi_ns(clocks) * terra_timing::units_per_slot;
            check(units + 512 * terra_timing::units_per_slot == total / 400, "RAM copy charged the wrong slot count");
            check(terra_cd::copy_remainder == total % 400, "RAM copy discarded fractional time");
        }
        check(terra_timing::cd_fifo_copy_units(0x06004000u, 0x00200000u, 12) == 12, "ordinary memory copy");
    }
    check(terra_timing::cd_fifo_copy_units(0x25818000u, 0x00200000u, 12) == 12, "untimed FIFO copy");
    State saved;
    const unsigned remainder = terra_cd::copy_remainder;
    check(remainder != 0, "save test needs a partial issue unit");
    cdpos_state(saved);
    cd_init();
    check(terra_cd::copy_remainder == 0, "power-on copy clock");
    saved.loading = true;
    cdpos_state(saved);
    check(terra_cd::copy_remainder == remainder, "saved FIFO timing");
    older.loading = true;
    cdpos_state(older);
    check(terra_cd::copy_remainder == 0, "legacy FIFO timing");
}

int main() {
    g_cfg.accurate_drive = true;
    positioned_seek();
    play(1);
    play(3);
    // Poll halfway into the first sector. The physical delivery deadline is unchanged.
    play(3, sector_ns / 2);
    selector_reports();
    fifo_counts();
    timed_command();
    selector_completion();
    stereo_audio(true);
    stereo_audio(false);
    cpu_fifo_copy();
}
