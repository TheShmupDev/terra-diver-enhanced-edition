#pragma once
#include "disc.h"

namespace game_download {
enum class Media { Saturn, Arcade, PlayStation };
enum class Phase { Idle, Download, Verify, Unpack, Import };
struct Status {
    std::atomic<Phase> phase{Phase::Idle};
    std::atomic<unsigned> attempt{1};
    std::atomic<uint64_t> bytes{0}, total{0};
};
void install(Media media, const std::filesystem::path &home,
             disc::Progress &progress, Status &status);
}
