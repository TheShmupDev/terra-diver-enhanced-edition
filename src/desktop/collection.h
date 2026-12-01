#pragma once
#include <filesystem>

bool terra_has_ps_media(const std::filesystem::path& folder);
bool terra_has_media(const std::filesystem::path& folder, bool playstation);
int terra_media_library(const std::filesystem::path& folder);
