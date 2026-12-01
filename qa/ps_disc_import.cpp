// Usage: terra_check_ps_import game.iso track01.bin game.cue fresh_test_folder
#include "../setup/ps_disc.h"
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace fs = std::filesystem;

void require(bool result, const char *message) {
    if (!result) throw std::runtime_error(message);
}

int main(int argc, char **argv) try {
    if (argc != 5) throw std::runtime_error("Pass the PS1 ISO, data BIN, CUE and a fresh test directory.");
    const fs::path root = fs::u8path(argv[4]);
    require(fs::create_directory(root), "Choose an unused test directory.");
    for (int i = 1; i <= 3; ++i) {
        disc::Progress progress;
        auto source = fs::u8path(argv[i]);
        auto destination = root / std::to_string(i);
        require(ps_disc::recognizes(source), "Failed to recognize PS1 image.");
        ps_disc::import(source, destination, progress);
        require(progress.tracks == 3 && ps_disc::installed(destination), "Failed to import the complete ship.");
    }
    auto dest = root / "1";
    disc::Progress progress;
    progress.cancel = true;
    try { ps_disc::import(fs::u8path(argv[1]), root / "cancelled", progress); }
    catch (const std::runtime_error &) {}
    require(!fs::exists(root / "cancelled"), "Cancelled import published ship data.");
    progress.cancel = false;
    auto bad = root / "missing-track.cue";
    std::ofstream(bad) << "FILE \"missing.bin\" BINARY\n TRACK 01 MODE2/2352\n INDEX 01 00:00:00\n";
    auto invalid = root / "wrong.iso";
    std::ofstream(invalid) << "Invalid disc";
    for (auto path : {bad, invalid}) {
        bool failed = false;
        try { ps_disc::import(path, dest, progress); }
        catch (const std::exception &) { failed = true; }
        require(failed && ps_disc::installed(dest), "Failed image replaced a previous import.");
    }
    std::ofstream(dest / "oubu-web.bin") << "damaged";
    std::ofstream(dest / "unrelated.txt") << "keep";
    require(!ps_disc::installed(dest), "Accepted damaged ship data.");
    ps_disc::import(fs::u8path(argv[2]), dest, progress);
    require(ps_disc::installed(dest) && fs::exists(dest / "unrelated.txt"), "Repair damaged other data.");
    std::cout << "ISO, raw BIN, CUE, cancellation, invalid images and repair passed.\n";
    return 0;
} catch (const std::exception &e) {
    std::cerr << e.what() << '\n';
    return 1;
}
