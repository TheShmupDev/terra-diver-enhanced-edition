#pragma once
#include <filesystem>

bool terra_has_media(const std::filesystem::path& folder);
int terra_media_library(const std::filesystem::path& folder);
