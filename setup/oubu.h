#pragma once
#include "disc.h"

namespace oubu {
bool installed(const std::filesystem::path &folder);
void install(const std::filesystem::path &bundle, const std::filesystem::path &target);
void prepare_saturn(const std::filesystem::path &home, disc::Progress &progress);
}
