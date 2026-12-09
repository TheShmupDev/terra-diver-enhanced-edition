#pragma once
#include "disc.h"

namespace arcade {
enum class ZipKind { Auto, Bios, Game };
struct Files {
    std::filesystem::path game, bios, prepared;
    std::optional<setup::media::FileStamp> game_stamp, bios_stamp;
    bool game_verified() const { return game_stamp && setup::media::stamp(game) == game_stamp; }
    bool bios_verified() const { return bios_stamp && setup::media::stamp(bios) == bios_stamp; }
    void select(const std::filesystem::path &source, ZipKind kind = ZipKind::Auto);
    bool complete() const { return !prepared.empty() || (!game.empty() && !bios.empty()); }
};
bool installed(const std::filesystem::path &library);
std::optional<setup::media::LibraryStamp> installed_stamp(const std::filesystem::path& library);
bool verified(const std::filesystem::path &library);
void import(const Files &source, const std::filesystem::path &library, disc::Progress &progress);
}
