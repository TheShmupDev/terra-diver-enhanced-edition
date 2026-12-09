#pragma once
#include "disc.h"

namespace arcade {
enum class ZipKind { Auto, Bios, Game };
struct Files {
    std::filesystem::path game, bios, prepared;
    void select(const std::filesystem::path &source, ZipKind kind = ZipKind::Auto);
    bool complete() const { return !prepared.empty() || (!game.empty() && !bios.empty()); }
};
bool installed(const std::filesystem::path &library);
bool verified(const std::filesystem::path &library);
void import(const Files &source, const std::filesystem::path &library, disc::Progress &progress);
}
