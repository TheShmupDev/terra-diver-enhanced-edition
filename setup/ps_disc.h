#pragma once
#include "disc.h"

namespace ps_disc {
bool recognizes(const std::filesystem::path &path);
bool installed(const std::filesystem::path &directory);
void import(const std::filesystem::path &image, const std::filesystem::path &directory, disc::Progress &progress);
}
