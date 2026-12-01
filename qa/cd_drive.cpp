// Exercise the CD block through its SH-2 command registers with a controlled clock.
#include "saturn.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>

SaturnConfig g_cfg;
static uint64_t now;
static unsigned sectors;

uint64_t sat_now() { return now; }
void sat_trace(const char*, ...) {}
void sat_note(const char*, ...) {}
[[noreturn]] void sat_fatal(const char*, ...) { std::abort(); }
[[noreturn]] void state_fail(const char*) { std::abort(); }
uint32_t cdrom_leadout() { return 5000; }
bool cdrom_is_audio(uint32_t) { return false; }
int cdrom_tracks(CdTrack* out, int capacity) {
    if (capacity) out[0] = {150, 0x41};
    return 1;
}
bool cdrom_read(uint32_t, uint8_t* raw) {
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

int main() {
    g_cfg.accurate_drive = true;
    positioned_seek();
    play(1);
    play(3);
    // Poll halfway into the first sector. The physical delivery deadline is unchanged.
    play(3, sector_ns / 2);
}
