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

static void cd_dma_tick() {
    if (!cd_dma_active) return;
#ifdef TERRA_STATE_ARCADE
    const uint64_t now = master_bus_time();
    if (now < cd_dma_time) return;
#else
    const uint64_t now = sat_now();
#endif
    uint64_t words = onchip_phi_clocks(now - cd_dma_time) / 16;
    while (words && cd_dma_active) {
        unsigned level = 0;
        while (level < 3 && !cd_dma[level].remaining) ++level;
        if (level == 3) break;
        auto& transfer = cd_dma[level];
        const uint64_t needed = (transfer.remaining + 3u) / 4u;
        const uint32_t units = uint32_t(words < needed ? words : needed);
        const uint32_t bytes = units == needed ? transfer.remaining : units * 4u;
#ifdef TERRA_STATE_ARCADE
        const unsigned read_add = sprite_read_add[level];
#else
        constexpr unsigned read_add = 0;
#endif
        copy(transfer.source, transfer.dest, bytes, read_add, transfer.write_add);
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

static uint32_t cd_dma_status() {
    cd_dma_tick();
    uint32_t status = cd_dma_active;
    if ((status & 0x10) && (status & 0x1100)) status |= 1u << 16;
    if ((status & 0x100) && (status & 0x1000)) status |= 1u << 17;
    return status;
}
