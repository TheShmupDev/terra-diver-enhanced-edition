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

uint64_t stv_vdp1_write_time() {
    return sprite_write_time == UINT64_MAX ? master_bus_time() : sprite_write_time;
}

// The cartridge supplies a longword every 16 clocks. VDP1 can fetch a
// sprite row between two writes even when the SCU services both in one poll.
static void copy_arcade_dma(CdDma& transfer, uint32_t bytes, unsigned read_add) {
    copying_dma = true;
    if (transfer.dest >= 0x05c00000 && transfer.dest < 0x05c80000) {
        const uint64_t now = master_bus_time();
        for (uint32_t offset = 0; offset < bytes; offset += 4) {
            // A shared-bus request can flush a pending burst at the current access.
            sprite_write_time = std::min(now, cd_dma_time + onchip_phi_ns(uint64_t(offset / 4) * 16));
            copy(transfer.source, transfer.dest, std::min(4u, bytes - offset), read_add, transfer.write_add);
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
        copy_arcade_dma(transfer, bytes, read_add);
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
