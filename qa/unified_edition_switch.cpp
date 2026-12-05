// Test the actual packaged-engine command builder without user media or profiles.
#include "desktop/game_session.h"
#include <cassert>
#include <iostream>
int main(int argc, char** argv) {
    assert(argc == 2);
    using namespace terra_session;
    const fs::path root = fs::u8path(argv[1]);
    assert(fs::is_directory(root) && fs::is_empty(root));
    fs::create_directories(root / "disc");
    fs::create_directories(root / "stv");
#ifdef _WIN32
    const auto ext = ".exe";
#else
    const auto ext = "";
#endif
    const auto saturn = root / (std::string("TerraDiver") + ext);
    const auto arcade = root / (std::string("TerraDiverSTV") + ext);
    std::ofstream{saturn}; std::ofstream{arcade};
    const auto cue = utf8(root / "disc/game.cue");
    const auto cfg = utf8(root / "settings.ini");
    const auto bup = utf8(root / "backup.bin");
    const auto queue = utf8(root / "pending");
    std::ofstream{cue};
    current = {utf8(saturn), "--cue", cue, "--settings", cfg, "--save", bup, "--ranked-replays", queue};
    assert(other_game(current, false, root).empty()); // Do not offer absent target media.
    const auto cart = utf8(root / "stv/cartridge.bin");
    std::ofstream{cart};
    other = other_game(current, false, root);
    assert(option(other, "--cartridge") == cart && has_flag(other, "--unified-arcade"));
    assert(!has_flag(other, "--enhanced") && !has_flag(other, "--oubu"));
    change_game(Action::SwitchEdition, false);
    assert(current.front() == utf8(arcade) && option(current, "--settings") == cfg);
    assert(option(current, "--ranked-replays") == queue);
    assert(option(current, "--save") == utf8(root / "stv.eep"));
    change_game(Action::Restart, true);
    assert(current.front() == utf8(arcade) && has_flag(current, "--unified-arcade"));
    change_game(Action::SwitchEdition, true);
    assert(current.front() == utf8(saturn) && option(current, "--save") == bup);
    assert(!has_flag(current, "--unified-arcade") && option(current, "--settings") == cfg);
    assert(!other_game(other, true, root).empty());
    fs::remove(cue);
    assert(other_game(other, true, root).empty());
    std::cout << "Edition switch resolved installed Arcade and Saturn in both directions. "
                 "Missing media was rejected, shared settings and saves preserved.\n";
}
