#include "../setup/arcade.h"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string_view>

namespace fs = std::filesystem;
using arcade::ZipKind;

int main(int argc, char **argv) try {
    if (argc != 4 || !fs::is_directory(argv[1]) || !fs::is_empty(argv[1]))
        throw std::runtime_error("Pass an empty fixture folder and paths to user-owned valid game and BIOS ZIPs.");
    const fs::path base = argv[1], original_game = argv[2], original_bios = argv[3];
    const auto rom = base / "rom", bios = base / "bios", combined = base / "combined";
    const auto bad_game = base / "wrong-game", bad_bios = base / "wrong-bios";
    for (const auto &dir : {rom, bios, combined, bad_game, bad_bios}) fs::create_directory(dir);
    const auto game_zip = rom / "SOKYUGRT.ZIP", bios_zip = bios / "STVBIOS.ZIP";
    const auto wrong_file = rom / "other.zip";
    const auto combined_game = combined / "sokyugrt.zip", combined_bios = combined / "stvbios.zip";
    for (const auto &dst : {game_zip, combined_game, bad_bios / "sokyugrt.zip"})
        fs::copy_file(original_game, dst);
    for (const auto &dst : {bios_zip, combined_bios, bad_game / "stvbios.zip", wrong_file})
        fs::copy_file(original_bios, dst);
    fs::copy_file(original_bios, bad_bios / "sokyugrt.zip.bad-name");
    fs::copy_file(original_game, bad_bios / "stvbios.zip"); // Correct filename and valid ZIP, wrong content.
    fs::copy_file(original_bios, bad_game / "sokyugrt.zip");
    fs::create_directory(rom / "stvbios.zip"); // A directory with the expected filename is not a sibling.

    auto require = [](bool result, const char* what) {
        if (!result) throw std::runtime_error(what);
    };
    auto reject = [&](auto action, std::string_view message) {
        try { action(); }
        catch (const std::exception &e) {
            require(std::string_view(e.what()).find(message) != std::string_view::npos, e.what());
            return;
        }
        throw std::runtime_error("Invalid selection did not fail.");
    };
    arcade::Files files;
    reject([&] { files.select(wrong_file, ZipKind::Game); }, "sokyugrt.zip");
    reject([&] { files.select(game_zip, ZipKind::Bios); }, "stvbios.zip");
    require(!files.complete() && files.game.empty(), "An incorrect explicit ZIP changed the selection.");
    files.select(game_zip, ZipKind::Game);
    require(files.game == game_zip && !files.complete(), "Game-only ZIP did not wait for the BIOS.");
    files.select(bios_zip, ZipKind::Bios);
    require(files.complete() && files.bios == bios_zip, "Separate BIOS selection did not complete setup.");

    arcade::Files reverse;
    reverse.select(bios_zip, ZipKind::Bios);
    require(reverse.bios == bios_zip && !reverse.complete(), "BIOS-only ZIP did not wait for the ROM.");
    reverse.select(combined_game, ZipKind::Game);
    require(reverse.complete() && reverse.game == combined_game && reverse.bios == bios_zip,
            "A valid sibling overwrote an explicitly selected BIOS.");

    arcade::Files bios_first, game_first, dropped_folder, bad_bios_sibling, bad_game_sibling;
    bios_first.select(combined_bios, ZipKind::Bios);
    game_first.select(combined_game, ZipKind::Game);
    dropped_folder.select(combined);
    for (const auto &pair : {bios_first, game_first, dropped_folder})
        require(pair.complete() && pair.game == combined_game && pair.bios == combined_bios,
                "Valid matching sibling was not detected both ways.");
    bad_bios_sibling.select(bad_bios / "sokyugrt.zip", ZipKind::Game);
    require(!bad_bios_sibling.complete() && bad_bios_sibling.bios.empty(),
            "Wrong named BIOS sibling was incorrectly selected.");
    bad_game_sibling.select(bad_game / "stvbios.zip", ZipKind::Bios);
    require(!bad_game_sibling.complete() && bad_game_sibling.game.empty(),
            "Wrong named game sibling was incorrectly selected.");
    reject([&] { bad_game_sibling.select(bad_game / "sokyugrt.zip", ZipKind::Game); }, "Missing chip");
    require(bad_game_sibling.bios == bad_game / "stvbios.zip" && bad_game_sibling.game.empty(),
            "An invalid explicit selection broke the validated BIOS.");
    reject([&] { bad_bios_sibling.select(bad_bios / "stvbios.zip", ZipKind::Bios); }, "Missing chip");
    require(bad_bios_sibling.game == bad_bios / "sokyugrt.zip" && bad_bios_sibling.bios.empty(),
            "An invalid explicit BIOS broke the validated game ZIP.");
    bad_bios_sibling.select(bios_zip, ZipKind::Bios);
    disc::Progress progress;
    const auto destination = base / "installed";
    arcade::import(bad_bios_sibling, destination, progress);
    require(arcade::installed(destination) && arcade::verified(destination), "Replacement from a separate folder did not pass verification.");
    arcade::Files prepared;
    prepared.select(destination);
    require(prepared.prepared == destination, "Prepared local folder import was lost.");
    // The previous readiness size check alone would accept this same-size bad firmware.
    { std::fstream corrupt(destination / "firmware.bin", std::ios::in | std::ios::out | std::ios::binary);
      const int original = corrupt.get();
      corrupt.seekp(0);
      corrupt.put(static_cast<char>(original ^ 0x80)); }
    require(arcade::installed(destination) && !arcade::verified(destination),
            "A same-sized changed BIOS must not get an installed tick after restart.");
    std::cout << "PASS both explicit ZIP orders, matching siblings, wrong siblings, separate folders and validated local install.\n";
    return 0;
} catch (const std::exception &e) {
    std::cerr << e.what() << '\n';
    return 1;
}
