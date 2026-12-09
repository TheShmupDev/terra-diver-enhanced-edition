#pragma once

#include <filesystem>

namespace setup {
// Reset only the gameplay preferences this profile knows how to restore.
// Does not touch any other profile files. A failure is reported before reloading the UI.
void reset_game_settings(const std::filesystem::path& profile);
}
