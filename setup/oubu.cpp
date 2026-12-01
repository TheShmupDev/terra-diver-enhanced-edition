// Prepare the legacy Saturn image used by older Ōbu replays.
#include "oubu.h"
#include "ps_disc.h"
#include <array>
#include <fstream>
#include <iomanip>
#include <random>
#include <sstream>
#include <vector>

namespace fs = std::filesystem;
namespace {
using Bytes = std::vector<uint8_t>;
Bytes read_file(const fs::path &path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) throw std::runtime_error("Cannot read ship data.");
    return {std::istreambuf_iterator<char>(in), {}};
}
std::string hex(const uint8_t *bytes, size_t size) {
    std::ostringstream out;
    out << std::hex << std::setfill('0');
    for (size_t i = 0; i < size; ++i) out << std::setw(2) << unsigned(bytes[i]);
    return out.str();
}
}
void oubu::prepare_saturn(const fs::path &home, disc::Progress &progress) {
    const auto donor = home / "ps1-oubu", original = home / "disc", variant = home / "saturn-oubu";
    if (!ps_disc::installed(donor) || !disc::installed(original))
        throw std::runtime_error("Missing Saturn disc or Oubu ship files.");
    const auto image_size = fs::file_size(original / "track01.bin") / 2352 * 2048;
    if (fs::is_regular_file(variant / "oubu.iso") && fs::file_size(variant / "oubu.iso") == image_size &&
        fs::is_regular_file(variant / "game.cue") && fs::file_size(variant / "game.cue") > 0 &&
        fs::is_regular_file(variant / "tables.txt") && fs::file_size(variant / "tables.txt") > 0) return;
    fs::create_directories(variant);
    auto work = variant / std::to_string(std::random_device{}());
    if (!fs::create_directory(work)) throw std::runtime_error("Could not stage the Saturn ship.");
    struct Cleanup { fs::path path; ~Cleanup() { std::error_code ec; fs::remove_all(path, ec); } } cleanup{work};
    std::ifstream source(original / "track01.bin", std::ios::binary);
    std::ofstream image(work / "oubu.iso", std::ios::binary);
    std::array<char, 2352> sector;
    while (source.read(sector.data(), sector.size())) {
        if (progress.cancel) throw std::runtime_error("Import cancelled.");
        image.write(sector.data() + 16, 2048);
    }
    if (!source.eof() || source.gcount() || uint64_t(image.tellp()) != image_size)
        throw std::runtime_error("Cannot copy the Saturn data track.");
    auto art = read_file(donor / "oubu.bin"), web = read_file(donor / "oubu-web.bin");
    for (int lba : {2983, 3046}) {
        image.seekp(lba * 2048 + 640);
        image.write(reinterpret_cast<const char *>(art.data()), 128000);
    }
    for (int offset : {0x1b26, 0x1b66}) {
        image.seekp(290 * 2048 + offset);
        image.write(reinterpret_cast<const char *>(art.data() + 128000), 30);
    }
    image.close();
    if (!image) throw std::runtime_error("Could not save the Saturn ship image.");
    std::ifstream cooked(work / "oubu.iso", std::ios::binary);
    std::array<uint8_t, 32> shots;
    cooked.seekg(38 * 2048 + 0x73c8c - 0x4000);
    if (!cooked.read(reinterpret_cast<char *>(shots.data()), shots.size()))
        throw std::runtime_error("Missing Saturn shot patterns.");
    std::ofstream tables(work / "tables.txt");
    tables << "SOQ:0606D0F0=0000000100000002,SOQ:0606D104=0009,SOQ:0606D10C=0001,"
              "SOQ:0606B0EC=0480,SOQ:06073C6C=" << hex(shots.data(), shots.size())
           << ",SOQ:41001000=" << hex(web.data(), web.size()) << '\n';
    std::ifstream layout(original / "game.cue");
    std::ofstream cue(work / "game.cue");
    for (std::string line; std::getline(layout, line);) {
        if (line == "FILE \"track01.bin\" BINARY") line = "FILE \"oubu.iso\" BINARY";
        else if (line.rfind("FILE \"track", 0) == 0) line.insert(6, "../disc/");
        else if (line == "  TRACK 01 MODE1/2352") line = "  TRACK 01 MODE1/2048";
        cue << line << '\n';
    }
    tables.close(); cue.close(); cooked.close();
    if (!layout.eof() || !cue || !tables) throw std::runtime_error("Could not save the Saturn ship layout.");
    if (progress.cancel) throw std::runtime_error("Import cancelled.");
    for (auto name : {"oubu.iso", "tables.txt", "game.cue"}) fs::rename(work / name, variant / name);
}
