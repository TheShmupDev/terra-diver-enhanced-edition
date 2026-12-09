// Run without a window. With two paths, exercise the packaged launcher against a fixture feed.
#include "../setup/launcher_update.h"
#include <iostream>
#include <stdexcept>

using namespace setup;
using State = LauncherUpdate::State;

void require(bool valid, const char* message) {
    if (!valid) throw std::runtime_error(message);
}

void wait(LauncherUpdate& updater, State initial) {
    auto deadline = SDL_GetTicks() + 120000;
    while (updater.state == initial || updater.state == State::Installing) {
        updater.poll();
        if (SDL_GetTicks() > deadline) throw std::runtime_error("Update timed out.");
        SDL_Delay(10);
    }
}

int main(int argc, char** argv) {
    try {
        const std::string file = "package.deb", hash(64, 'a');
        const auto row = "\n" + file + " 128 " + hash + "\n";
        require(newer_package("0.10.0" + row, "0.9.12", file)->bytes == 128, "Numeric version ordering failed");
        require(!newer_package("1.0.0" + row, "1.0.0", file), "Equal version offered");
        require(!newer_package("0.9.9" + row, "1.0.0", file), "Downgrade offered");
        for (const auto& invalid : {"1.0../x" + row, "01.0.0" + row, "1.0.1" + row + row,
                 "1.0.1\nother 128 " + hash, "1.0.1\n" + file + " 128 bad", "1.0.1\n" + file + " 9999999999 " + hash}) {
            bool rejected = false;
            try { newer_package(invalid, "1.0.0", file); }
            catch (const std::runtime_error&) { rejected = true; }
            require(rejected, "Malformed manifest accepted");
        }
        require(parse_release_notes("- First\n- Second\r\n").size() == 2, "Release notes were not parsed");
        require(parse_release_notes("- Only one\n").empty(), "One release bullet was accepted");
        require(parse_release_notes("- A\n- B\n- C\n- D\n- E\n").empty(), "Too many release bullets were accepted");
        require(parse_release_notes("- A\n- B\t\n").empty(), "Control character accepted");
        if (argc == 1) return 0;
        if (argc != 4) throw std::runtime_error("Expected profile folder, resources folder and fixture scenario.");
        LauncherUpdate update(std::filesystem::u8path(argv[1]), std::filesystem::u8path(argv[2]));
        wait(update, State::Checking);
        std::string scenario = argv[3];
        if (scenario == "refresh") {
            require(update.state == State::Current, "Expected current version before refresh");
            update.poll(SDL_GetTicks() + 300001);
            require(update.state == State::Checking, "Running launcher did not recheck");
            wait(update, State::Checking);
        }
        if (scenario == "offline") require(update.state == State::Failed, "Expected offline state");
        else if (scenario == "current") require(update.state == State::Current, "Expected current version");
        else {
            require(update.state == State::Available, update.message.c_str());
            const auto deadline = SDL_GetTicks() + 5000;
            while (update.startup_pending() && SDL_GetTicks() < deadline) {
                update.poll();
                SDL_Delay(10);
            }
            require(update.state == State::Available, "Notes changed the update offer");
            if (scenario == "no-notes") {
                require(update.notes.empty(), "Notes were present despite missing asset");
                return 0;
            }
            require(update.notes.size() == 2 && update.notes.front() == "New feature", "Release notes missing");
            if (scenario == "offer" || scenario == "refresh") return 0;
            update.upgrade();
            update.cancel_download();
            require(update.state == State::Available, "Cancelled update did not return to offer");
            update.upgrade();
            wait(update, State::Downloading);
            if (scenario == "corrupt") {
                require(update.state == State::Failed && update.message.find("integrity") != std::string::npos,
                        "Damaged package was not rejected");
            } else require(update.state == State::Restart, update.message.c_str());
        }
        return 0;
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
