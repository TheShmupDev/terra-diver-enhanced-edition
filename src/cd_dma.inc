// Included after the SCU's copy routine. The CD block has a 16-bit A-bus
// port. Each halfword read costs eight clocks. GFS polls DSTA while the
// transfer is in flight before ending the sector transfer.
struct CdDma {
    uint32_t source, dest, remaining, write_add, mode;
};
static CdDma cd_dma[3]{};
static uint64_t cd_dma_time;
static uint32_t cd_dma_active;
// A start request on a busy level stays latched until the current transfer ends.
// Stage 6 uploads turret textures while the same level streams background tiles.
static bool pending_dma_start[3]{};
static void dma_start(int level, uint64_t start_time);

#ifdef TERRA_STATE_ARCADE
static bool copying_dma;
static uint64_t sprite_write_time = UINT64_MAX;

uint64_t stv_sprite_dma_write_time() { return sprite_write_time; }

// The JUET reference services cartridge DMA in 127-clock windows. Its
// 16-bit B bus can publish the two halves of a texture word on different
// visits. Keep the window phase across CPU polls and in-flight save states.
static uint32_t sprite_dma_size[3]{};
static constexpr unsigned sprite_service_clocks = 127;

static void copy_arcade_dma(int level, CdDma& transfer, uint32_t bytes, unsigned read_add) {
    copying_dma = true;
    if (transfer.dest >= 0x05c00000 && transfer.dest < 0x05c80000) {
        const uint64_t now = master_bus_time();
        const bool cartridge = transfer.source >= 0x02000000u && transfer.source < 0x05000000u;
        const uint64_t elapsed = (sprite_dma_size[level] - transfer.remaining) / 4u * 16u;
        const uint64_t origin = cd_dma_time - std::min(cd_dma_time, onchip_phi_ns(elapsed));
        const auto service_time = [&](uint64_t clocks) {
            const uint64_t window = clocks / sprite_service_clocks * sprite_service_clocks;
            return std::min(now, origin + onchip_phi_ns(window));
        };
        for (uint32_t offset = 0; offset < bytes; offset += 4) {
            const uint64_t word = elapsed + uint64_t(offset / 4) * 16;
            // The SCU begins the cartridge read if the preceding write has
            // finished within this window. It checks again before the low half.
            sprite_write_time = cartridge ? service_time(word > 14 ? word - 14 : 0)
                                          : std::min(now, cd_dma_time + onchip_phi_ns(word - elapsed));
            const uint32_t count = std::min(4u, bytes - offset);
            const uint64_t low_time = cartridge ? service_time(word + 1) : sprite_write_time;
            if (count == 4 && low_time != sprite_write_time && bbus(transfer.dest)) {
                const uint32_t value = ld32(transfer.source);
                st16(transfer.dest, value >> 16);
                transfer.dest += transfer.write_add;
                sprite_write_time = low_time;
                st16(transfer.dest, value & 0xffff);
                transfer.dest += transfer.write_add;
                transfer.source += read_add;
            } else {
                copy(transfer.source, transfer.dest, count, read_add, transfer.write_add);
            }
        }
        sprite_write_time = UINT64_MAX;
    } else {
        copy(transfer.source, transfer.dest, bytes, read_add, transfer.write_add);
    }
    copying_dma = false;
}

static int active_dma_level() {
    for (int level = 2; level >= 0; --level) {
        if (cd_dma[level].remaining) return level;
    }
    return -1;
}
#endif

static void cd_dma_tick_until(uint64_t now) {
    if (!cd_dma_active || now < cd_dma_time) return;
    uint64_t words = onchip_phi_clocks(now - cd_dma_time) / 16;
    while (words && cd_dma_active) {
#ifdef TERRA_STATE_ARCADE
        const int level = active_dma_level();
        if (level < 0) break;
#else
        unsigned level = 0;
        while (level < 3 && !cd_dma[level].remaining) ++level;
        if (level == 3) break;
#endif
        auto& transfer = cd_dma[level];
        const uint64_t needed = (transfer.remaining + 3u) / 4u;
        const uint32_t units = uint32_t(words < needed ? words : needed);
        const uint32_t bytes = units == needed ? transfer.remaining : units * 4u;
#ifdef TERRA_STATE_ARCADE
        const unsigned read_add = sprite_read_add[level];
        copy_arcade_dma(level, transfer, bytes, read_add);
#else
        constexpr unsigned read_add = 0;
        copy(transfer.source, transfer.dest, bytes, read_add, transfer.write_add);
#endif
        transfer.remaining -= bytes;
        words -= units;
        cd_dma_time += onchip_phi_ns(uint64_t(units) * 16);
        if (!transfer.remaining) {
            if (read_add && (transfer.mode & (1u << 16))) g_dma[level].r = transfer.source;
            if (g_dma[level].md & (1u << 8)) g_dma[level].w = transfer.dest;
            cd_dma_active &= ~(0x10u << (level * 4));
            scu_raise(level == 0 ? IRQ_DMA0 : level == 1 ? IRQ_DMA1 : IRQ_DMA2);
            if (pending_dma_start[level]) {
                pending_dma_start[level] = false;
                dma_start(level, cd_dma_time);
            }
        }
    }
}

static void cd_dma_tick() {
#ifdef TERRA_STATE_ARCADE
    cd_dma_tick_until(master_bus_time());
#else
    cd_dma_tick_until(sat_now());
#endif
}

#ifdef TERRA_STATE_ARCADE
// JUET finishes these texture uploads between ordinary device polls. Its
// 40 x 40 ship frame takes 6,400 SH-2 clocks. Each 32 x 32 effect tile
// takes 4,096 clocks. The completion IRQ can interrupt the guest's sprite code.
static void poll_sprite_completion() {
    if (!cd_dma_active || copying_dma) return;
    const int level = active_dma_level();
    if (level < 0) return;
    const auto& transfer = cd_dma[level];
    if (sprite_read_add[level] != 4 || transfer.write_add != 2 ||
        transfer.dest < 0x05c00000u || transfer.dest >= 0x05c80000u) return;

    // The moving cursors retain the same end addresses after a partial copy
    // or a state restore, even for older states without the initial DMA size.
    const uint32_t source_end = transfer.source + transfer.remaining;
    const uint32_t size = sprite_dma_size[level];
    const bool ship_frame = size <= 0x640 && source_end == 0x02c05dc8u + 0x640;
    // These effect tiles share a slot across pilots. JUET's measured pair
    // runs with the S.O.Q.-004 animation table in the P1 sprite object.
    const bool effect_tile = size <= 0x400 &&
        (source_end == 0x02c49998u + 0x400 || source_end == 0x02c49d98u + 0x400) &&
        transfer.dest + transfer.remaining == 0x05c7ed40u + 0x400 &&
        (ld32(0x0607c440u + 0x84) & 0x1fffffffu) == 0x02be5cc8u;
    if (!ship_frame && !effect_tile) return;

    const uint64_t words = (transfer.remaining + 3u) / 4u;
    const uint64_t now = master_bus_time();
    if (now >= cd_dma_time + onchip_phi_ns(16 * words)) cd_dma_tick_until(now);
}

void stv_check_interrupt(SH2Context& cpu) {
    poll_sprite_completion();
    if (g_ist & ~g_ims & 0x3fff) scu_deliver(cpu);
}

void stv_timing::poll_copy_dma() {
    if (cd_dma_active && !copying_dma) cd_dma_tick();
}

// A CPU access to the shared A or B bus completes the outstanding cartridge burst.
// During the Stage 4 load the VBlank handler first requests it halfway through a 128 KiB copy.
void stv_request_graphics_bus(uint32_t address) {
    if (!cd_dma_active || copying_dma) return;
    const bool cartridge_bus = address >= 0x02000000 && address < 0x05900000;
    const bool video_bus = address >= 0x05a00000 && address < 0x05fc0000;
    if (!cartridge_bus && !video_bus) return;
    const int level = active_dma_level();
    if (level < 0) return;
    const auto& transfer = cd_dma[level];
    if (transfer.source >= 0x02000000 && transfer.source < 0x05000000 &&
        transfer.dest >= 0x05c00000 && transfer.dest < 0x05fc0000) {
        const uint64_t words = (transfer.remaining + 3u) / 4u;
        cd_dma_tick_until(cd_dma_time + onchip_phi_ns(16 * words) + 1);
    }
}
#endif

static uint32_t cd_dma_status() {
    cd_dma_tick();
    uint32_t status = cd_dma_active;
    if ((status & 0x10) && (status & 0x1100)) status |= 1u << 16;
    if ((status & 0x100) && (status & 0x1000)) status |= 1u << 17;
    return status;
}
