#include "media_probe.h"

// The Rev A and JUET shared music cues have identical SCSP tone and sequence
// banks. The volume at offset four in each 12-byte cue record sets its mix.
static constexpr uint8_t saturn_music_levels[] = {
    119,119,115,116,116,113,119,113,110,120,114,111,110,111,115,118,117,116,113,112
};

void stv_media(bool music, bool bullets) {
    enhanced::saturn_music = music;
    if (music) {
        for (unsigned i = 0; i < std::size(saturn_music_levels); ++i) {
            const auto off = 0x1000 + (0x0606186c - 0x06004000) + 12 * (0x5a + i) + 4;
            cartridge[2 * off + 1] = cartridge[0x200000 + off] =
                cartridge[0x300000 + off] = saturn_music_levels[i];
        }
    }
    // The verified split-track Rev A image stores PREB_DAT.BIN at sector 3624.
    // Its common weapon and enemy-shot sprite directories are reused by later
    // stages. Read the original texture records, including raw and packed art.
    std::vector<uint8_t> pack;
    enhanced::saturn_bullet_art_available = terra_stv_media::read_rev_a_bullets(enhanced_data_track, pack);
    if (!bullets) return;
    if (!enhanced::saturn_bullet_art_available) {
        sat_note("Saturn bullet graphics need the imported Rev A data track. Using ST-V graphics.");
        if (!g_cfg.headless) host_notify("Using ST-V bullet graphics", "Import the Saturn disc to use its artwork.");
        return;
    }

    // Let the cabinet upload, animate and draw the alternate source as usual.
    const uint32_t mount = 0x22000000u + uint32_t(cartridge.size());
    auto map_textures = [&](size_t rom, size_t disc, unsigned count) {
        for (unsigned i = 0; i < count; ++i, rom += 8, disc += 8) {
            uint32_t pointer = 0;
            for (int j = 4; j < 8; ++j) pointer = (pointer << 8) | pack[disc + j];
            pointer = mount + (pointer - 0x00200000u);
            std::copy_n(pack.data() + disc, 4, cartridge.data() + rom);
            for (int j = 7; j >= 4; --j, pointer >>= 8) cartridge[rom + j] = uint8_t(pointer);
        }
    };
    for (unsigned slot : {0xc0u, 0xe0u}) {
        const size_t offset = 8 * (slot - 1);
        map_textures(0xbbc76c + offset, 0x3f36c + offset, 16);
    }
    map_textures(0xd7b0d8, 0x5c130, 16); // Enemy-shot slots 110–11F.
    cartridge.insert(cartridge.end(), pack.begin(), pack.end());
    enhanced::saturn_bullets = true;
    sat_note("Loaded Saturn projectile artwork from Rev A.");
}
