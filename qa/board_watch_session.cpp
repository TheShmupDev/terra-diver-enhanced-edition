// Media-free native typed-handoff test. The synthetic files are never mounted
// in the game: this helper captures the arguments after the real cold bootstrap.
#include "../src/desktop/game_session.h"
#include <cassert>
#include <fstream>
#include <iostream>
#include <iterator>

int main(int argc, char** argv) {
    using namespace terra_session;
    read_child_flag(argc, argv);
    if (auto result = supervise(argc, argv, false, {})) return *result;
    const auto media = fs::u8path(option(current, "--cue"));
    const auto fixture = fs::u8path(option(current, "--test-tape"));
    const auto playing = fs::u8path(option(current, "--play-replay"));
    if (!playing.empty()) {
        assert(playing.filename() == "playing.tdr");
        assert(media.filename() == "probe.cue");
        assert(option(current, "--settings") == "profile/settings.ini");
        assert(!has_flag(current, "--save") && !has_flag(current, "--ranked-replays"));
        assert(!has_flag(current, "--record-replay") && !has_flag(current, "--resume") && !has_flag(current, "--test-tape"));
        assert(terra_replay::read(playing).fields == 450);
        assert(!consume_watch());
        std::cout << "Cold replay received one consumed ID payload, no live save/record flags.\n";
        return exit_code();
    }
    assert(media.filename() == "probe.cue" && !fixture.empty());
    std::ifstream input(fixture, std::ios::binary);
    const std::string bytes{std::istreambuf_iterator<char>(input), {}};
    assert(!bytes.empty() && prepare_watch);
    assert(prepare_watch(bytes, false, 4, true, 0).empty());
    const auto staged = replay_session / "watch.tdr";
    assert(fs::is_regular_file(staged));
    assert(!prepare_watch("bad recording", false, 4, true, 0).empty());
    assert(!fs::exists(staged));
    assert(!consume_watch());
    assert(prepare_watch(bytes, false, 4, true, 0).empty());
    action = Action::WatchReplay;
    return exit_code();
}
