static fs::path imported_bullet_track(const fs::path& cart_directory) {
    const auto root = cart_directory.parent_path();
    const auto portable = root / "disc" / "track01.bin";
    if (fs::is_regular_file(portable)) return portable;
    // The source importer retains the split-track CUE at its original path.
    std::ifstream location(root.parent_path() / "disc-location.txt");
    std::string line;
    if (!std::getline(location, line)) return {};
    const auto cue = fs::u8path(line);
    std::ifstream tracks(cue);
    while (std::getline(tracks, line)) {
        std::istringstream record(line);
        std::string field, file;
        // CUE paths contain literal backslashes on Windows, including inside quotes.
        if (record >> field && field == "FILE" && record >> std::quoted(file, '"', '\0'))
            return cue.parent_path() / fs::u8path(file);
    }
    return {};
}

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
    std::ifstream track(enhanced_data_track, std::ios::binary);
    std::vector<uint8_t> pack(523528);
    for (size_t at = 0; track && at < pack.size(); at += 2048) {
        track.seekg((3624 + at / 2048) * 2352 + 16);
        track.read(reinterpret_cast<char*>(pack.data() + at), std::min<size_t>(2048, pack.size() - at));
    }
    enhanced::saturn_bullet_art_available = track && sh2_crc32(pack.data(), pack.size()) == 0xee8c6c8b;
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
