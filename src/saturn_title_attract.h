#pragma once

#include "saturn.h"
#include "saturn/sh2.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>

namespace terra_saturn_title_attract {
// The English opening configures NBG0 for direct RGB on a 32-bit pattern-name
// table but leaves the bank empty and character zero holding an earlier image.
// Restore the original Rev A English opening's own tile/map pair for scanout,
// without rewriting guest memory between fields or affecting the static title.
inline constexpr unsigned picture_size=226688, map_size=16384, map_at=0x6c000;
inline constexpr uint32_t picture_crc=0x289c8d05u, map_crc=0xf17a9a60u;
inline constexpr unsigned logical_sector=2048, sector_budget=4;

template<std::size_t N>
struct DiscAsset {
    std::array<uint8_t,N> bytes{};
    uint32_t fad{};
    std::size_t at{};
    bool find(const char* name) {
        uint32_t length=0;
        return cdrom_find(name,&fad,&length) && length==N;
    }
    bool read(unsigned& budget) {
        uint8_t raw[2352];
        while (at<N && budget) {
            if (!cdrom_read(fad+uint32_t(at/logical_sector),raw)) return false;
            const auto length=std::min<std::size_t>(logical_sector,N-at);
            std::copy_n(raw+16,length,bytes.begin()+at);
            at+=length;
            --budget;
        }
        return true;
    }
};

struct OpeningAssets {
    DiscAsset<picture_size> picture;
    DiscAsset<map_size> map;
    bool located{}, ready{}, failed{};
    void reset() {
        picture.fad=map.fad=0;
        picture.at=map.at=0;
        located=ready=failed=false;
    }
    // Use bounded host-side reads early in the opening instead of a bulk read
    // on the affected rendered field. This does not issue guest CD commands.
    void prefetch(uint32_t scene, uint32_t language) {
        if (ready || failed || language!=1 || scene<0x0f00 || scene>=0x0f18) return;
        if (!located) {
            located=picture.find("OPDEMO/ENG_TTL.CGB") && map.find("OPDEMO/ENG_TTL.PNB");
            if (!located) { failed=true; return; }
        }
        unsigned budget=sector_budget;
        if (!picture.read(budget) || !map.read(budget)) { failed=true; return; }
        if (picture.at==picture_size && map.at==map_size) {
            ready=sh2_crc32(picture.bytes.data(),picture_size)==picture_crc &&
                  sh2_crc32(map.bytes.data(),map_size)==map_crc;
            failed=!ready;
        }
    }
};

inline OpeningAssets opening;
inline uint16_t reg(unsigned a) {
    return uint16_t(g_vdp2_regs[a]<<8 | g_vdp2_regs[a+1]);
}
inline bool needs_restore(uint32_t scene, uint32_t language) {
    if (!opening.ready || language!=1 || (scene!=0x0f18 && scene!=0x0f19) ||
        reg(0x20)!=0x0009 || reg(0x28)!=0x0034 || reg(0x30)!=0x4000 ||
        reg(0x3a)!=0x0000 || reg(0x3c)!=0x0220 || reg(0x40)!=0x1b1b || reg(0x42)!=0x1b1b) return false;
    // The first opening can leave an empty map; later openings can leave a
    // previous scene's nonempty map. Keep an authentic pair if the native
    // game already supplied it, instead of keying on an incidental fill.
    return sh2_crc32(g_vdp2_vram+map_at,map_size)!=map_crc ||
           sh2_crc32(g_vdp2_vram,picture_size)!=picture_crc;
}

inline void prefetch() {
    if (!opening.ready && !opening.failed)
        opening.prefetch(ld16(0x0608ffb8),ld32(0x06090138));
}

template<class Compose>
inline void compose(Frame& frame, Compose normal) {
    if (!needs_restore(ld16(0x0608ffb8),ld32(0x06090138))) { normal(frame); return; }
    static std::array<uint8_t,picture_size> old_picture;
    static std::array<uint8_t,map_size> old_map;
    std::copy_n(g_vdp2_vram,picture_size,old_picture.begin());
    std::copy_n(g_vdp2_vram+map_at,map_size,old_map.begin());
    std::copy(opening.picture.bytes.begin(),opening.picture.bytes.end(),g_vdp2_vram);
    std::copy(opening.map.bytes.begin(),opening.map.bytes.end(),g_vdp2_vram+map_at);
    normal(frame);
    std::copy(old_picture.begin(),old_picture.end(),g_vdp2_vram);
    std::copy(old_map.begin(),old_map.end(),g_vdp2_vram+map_at);
}

} // namespace terra_saturn_title_attract
