#include "../setup/arcade.h"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string_view>

namespace fs = std::filesystem;

int main(int argc, char **argv) try {
    if (argc != 2 || !fs::is_directory(argv[1]))
        throw std::runtime_error("Pass a fresh temporary fixture folder.");
    const fs::path base = argv[1];
    const auto rom = base / "rom";
    const auto bios = base / "bios";
    const auto combined = base / "combined";
    for (const auto &dir : {rom, bios, combined}) fs::create_directory(dir);
    const auto game_zip = rom / "SOKYUGRT.ZIP";
    const auto bios_zip = bios / "STVBIOS.ZIP";
    const auto wrong_file = rom / "wrong.zip";
    for (const auto &file : {game_zip, bios_zip, wrong_file, combined / "sokyugrt.zip", combined / "stvbios.zip"})
        std::ofstream(file) << "not a valid ZIP";
    fs::create_directory(rom / "stvbios.zip"); // Do not treat a directory as the real BIOS.

    auto require = [](bool result, const char* what) {
        if (!result) throw std::runtime_error(what);
    };
    auto reject = [&](auto action, std::string_view message) {
        try { action(); }
        catch (const std::exception &e) {
            require(std::string_view(e.what()).find(message) != std::string_view::npos, e.what());
            return;
        }
        throw std::runtime_error("Invalid import did not fail.");
    };

    arcade::Files files;
    reject([&] { files.select(wrong_file); }, "sokyugrt.zip");
    require(!files.complete() && files.game.empty(), "An unrelated ZIP auto-selected its neighbour.");
    files.select(game_zip);
    require(files.game == game_zip && !files.complete(), "Game-only ZIP did not wait for the BIOS.");
    files.select(bios_zip);
    require(files.complete() && files.bios == bios_zip, "Separate BIOS selection did not complete setup.");

    arcade::Files reverse;
    reverse.select(bios_zip);
    require(reverse.bios == bios_zip && !reverse.complete(), "BIOS-only ZIP did not wait for the ROM.");
    reverse.select(game_zip);
    require(reverse.complete() && reverse.game == game_zip, "The reverse selection order failed.");

    arcade::Files pair;
    pair.select(combined);
    require(pair.complete(), "A folder containing both ZIPs did not complete selection.");
    disc::Progress progress;
    const auto destination = base / "installed";
    reject([&] { arcade::import(pair, destination, progress); }, "Invalid ZIP");
    require(!fs::exists(destination), "Invalid ZIP created a playable install.");
    std::cout << "Arcade local media selection and validation checks passed.\n";
    return 0;
} catch (const std::exception &e) {
    std::cerr << e.what() << '\n';
    return 1;
}
