#include "disc.h"
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <iomanip>
#include <random>
#include <set>
#include <sstream>
#include <stdexcept>
#include <vector>

namespace fs = std::filesystem;
namespace {
struct Track {
    int number;
    uint64_t size;
    const char *mode;
    int index;
    const char *sha1;
};
constexpr Track tracks[] = {
#include "tracks.inc"
};

// SHA-1 identifies a disc track against the existing revision manifest.
class Sha1 {
    uint32_t h[5] = {0x67452301, 0xefcdab89, 0x98badcfe, 0x10325476, 0xc3d2e1f0};
    uint8_t block[64]{};
    uint64_t bytes = 0;
    static uint32_t rot(uint32_t n, unsigned bits) {
        return (n << bits) | (n >> (32 - bits));
    }
    void compress(const uint8_t *p) {
        uint32_t w[80];
        for (int i = 0; i < 16; ++i, p += 4)
            w[i] = uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3];
        for (int i = 16; i < 80; ++i)
            w[i] = rot(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
        auto a = h[0], b = h[1], c = h[2], d = h[3], e = h[4];
        for (int i = 0; i < 80; ++i) {
            uint32_t f, k;
            if (i < 20) {
                f = (b & c) | (~b & d);
                k = 0x5a827999;
            } else if (i < 40) {
                f = b ^ c ^ d;
                k = 0x6ed9eba1;
            } else if (i < 60) {
                f = (b & c) | (b & d) | (c & d);
                k = 0x8f1bbcdc;
            } else {
                f = b ^ c ^ d;
                k = 0xca62c1d6;
            }
            uint32_t next = rot(a, 5) + f + e + k + w[i];
            e = d;
            d = c;
            c = rot(b, 30);
            b = a;
            a = next;
        }
        h[0] += a;
        h[1] += b;
        h[2] += c;
        h[3] += d;
        h[4] += e;
    }

  public:
    void add(const uint8_t *p, size_t n) {
        size_t used = bytes % 64;
        bytes += n;
        if (used) {
            size_t take = std::min(n, 64 - used);
            std::copy_n(p, take, block + used);
            p += take;
            n -= take;
            if (used + take == 64)
                compress(block);
        }
        while (n >= 64) {
            compress(p);
            p += 64;
            n -= 64;
        }
        if (n)
            std::copy_n(p, n, block);
    }
    std::string finish() {
        uint64_t bits = bytes * 8;
        uint8_t pad[64]{0x80};
        add(pad, 1 + (119 - bytes % 64) % 64);
        uint8_t len[8];
        for (int i = 0; i < 8; ++i)
            len[7 - i] = uint8_t(bits >> (8 * i));
        add(len, 8);
        std::ostringstream out;
        out << std::hex << std::setfill('0');
        for (auto word : h)
            out << std::setw(8) << word;
        return out.str();
    }
};
std::string name(int n) {
    char buf[20];
    std::snprintf(buf, sizeof(buf), "track%02d.bin", n);
    return buf;
}
std::string cue_text() {
    std::ostringstream out;
    for (const auto &t : tracks) {
        out << "FILE \"" << name(t.number) << "\" BINARY\n  TRACK " << std::setfill('0') << std::setw(2)
            << t.number << " " << t.mode << "\n";
        if (t.number != 1)
            out << "    INDEX 00 00:00:00\n";
        out << "    INDEX 01 " << std::setw(2) << t.index / 4500 << ":" << std::setw(2) << t.index / 75 % 60
            << ":" << std::setw(2) << t.index % 75 << "\n";
    }
    return out.str();
}
struct Scratch {
    fs::path dir;
    ~Scratch() {
        std::error_code ec;
        fs::remove_all(dir, ec);
    }
};
std::string copy_hash(std::istream &in, uint64_t count, const fs::path &file, disc::Progress &p) {
    std::ofstream out(file, std::ios::binary);
    std::array<uint8_t, 65536> buf;
    Sha1 hash;
    while (count) {
        if (p.cancel)
            throw std::runtime_error("Import cancelled. Your original files are safe.");
        auto n = std::min<uint64_t>(count, buf.size());
        if (!in.read(reinterpret_cast<char *>(buf.data()), n))
            throw std::runtime_error(
                "A disc file could not be read. Copy the original files to this computer and try again.");
        if (!out.write(reinterpret_cast<char *>(buf.data()), n))
            throw std::runtime_error(
                "There is not enough writable space for the game. Free 650 MB and try again.");
        hash.add(buf.data(), n);
        count -= n;
        p.bytes += n;
    }
    out.close();
    if (!out)
        throw std::runtime_error(
            "The game files could not be saved. Check the available storage and try again.");
    return hash.finish();
}
} // namespace
std::string disc::sha1(const uint8_t *bytes, size_t length) {
    Sha1 hash;
    hash.add(bytes, length);
    return hash.finish();
}
std::string disc::file_sha1(const fs::path &path, Progress &progress) {
    std::ifstream file(path, std::ios::binary);
    if (!file) throw std::runtime_error("Cannot open the downloaded file.");
    Sha1 hash;
    std::array<uint8_t, 65536> buffer;
    while (file) {
        if (progress.cancel) throw std::runtime_error("Download cancelled.");
        file.read(reinterpret_cast<char *>(buffer.data()), buffer.size());
        hash.add(buffer.data(), static_cast<size_t>(file.gcount()));
        progress.bytes += static_cast<uint64_t>(file.gcount());
    }
    if (!file.eof() || file.bad()) throw std::runtime_error("Cannot read the downloaded file.");
    return hash.finish();
}
bool disc::installed(const fs::path &library) {
    std::error_code ec;
    for (const auto &t : tracks)
        if (fs::file_size(library / name(t.number), ec) != t.size || ec)
            return false;
    const auto cue = cue_text();
    if (fs::file_size(library / "game.cue", ec) != cue.size() || ec)
        return false;
    std::ifstream in(library / "game.cue", std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in), {}) == cue;
}
std::optional<setup::media::LibraryStamp> disc::installed_stamp(const fs::path& library) {
    setup::media::LibraryStamp files;
    for (const auto& track : tracks) {
        const auto s = setup::media::stamp(library / name(track.number));
        if (!s || s->first != track.size) return {};
        files.push_back(*s);
    }
    const auto cue = setup::media::stamp(library / "game.cue");
    if (!cue) return {};
    files.push_back(*cue);
    return files;
}

bool disc::verified(const fs::path& library, Progress& progress) {
    if (!installed(library)) return false;
    try {
        for (const auto& track : tracks)
            if (file_sha1(library / name(track.number), progress) != track.sha1) return false;
    } catch (const std::runtime_error&) {
        return false;
    }
    return !progress.cancel.load();
}

void disc::import(const fs::path &selected, const fs::path &library, Progress &progress) {
    fs::path source = selected;
    if (!fs::exists(source))
        throw std::runtime_error(
            "Location not found. Choose your game folder.");
    bool folder = fs::is_directory(source);
    auto ext = source.extension().u8string();
    std::transform(ext.begin(), ext.end(), ext.begin(),
                   [](unsigned char ch) { return char(std::tolower(ch)); });
    if (!folder && ext != ".cue" && ext != ".bin" && ext != ".img")
        throw std::runtime_error(
            "Choose Saturn BIN tracks, or select ST-V Arcade for arcade ZIPs.");
    uint64_t total = 0;
    for (const auto &t : tracks)
        total += t.size;
    progress.begin_bytes(total);
    uint64_t verified_bytes = 0;
    std::vector<fs::path> candidates;
    if (!folder && ext != ".cue" && fs::file_size(source) == total)
        candidates.push_back(source);
    else {
        auto directory = folder ? source : source.parent_path();
        for (const auto &f : fs::directory_iterator(directory)) {
            if (!f.is_regular_file())
                continue;
            auto e = f.path().extension().u8string();
            std::transform(e.begin(), e.end(), e.begin(),
                           [](unsigned char c) { return char(std::tolower(c)); });
            if (e == ".bin" || e == ".img")
                candidates.push_back(f.path());
        }
    }
    if (candidates.empty())
        throw std::runtime_error("No BIN tracks here. Choose the extracted Saturn folder.");
    fs::create_directories(library.parent_path());
    std::random_device rng;
    fs::path temporary;
    do {
        temporary = library.parent_path() / ("import-" + std::to_string(rng()));
    } while (!fs::create_directory(temporary));
    Scratch scratch{temporary};
    std::set<int> found;
    for (const auto &path : candidates) {
        if (found.size() == std::size(tracks))
            break;
        const auto length = fs::file_size(path);
        std::ifstream in(path, std::ios::binary);
        if (length == total) {
            for (const auto &t : tracks) {
                if (found.count(t.number)) {
                    in.seekg(static_cast<std::streamoff>(t.size), std::ios::cur);
                    continue;
                }
                progress.bytes = verified_bytes;
                if (copy_hash(in, t.size, temporary / "candidate", progress) != t.sha1)
                    break;
                fs::rename(temporary / "candidate", temporary / name(t.number));
                found.insert(t.number);
                verified_bytes += t.size;
                progress.tracks = int(found.size());
            }
        } else {
            if (std::none_of(std::begin(tracks), std::end(tracks),
                             [&](auto &t) { return t.size == length && !found.count(t.number); }))
                continue;
            progress.bytes = verified_bytes;
            auto hash = copy_hash(in, length, temporary / "candidate", progress);
            for (const auto &t : tracks)
                if (hash == t.sha1) {
                    if (found.insert(t.number).second) {
                        fs::rename(temporary / "candidate", temporary / name(t.number));
                        verified_bytes += t.size;
                        progress.tracks = int(found.size());
                    }
                    break;
                }
        }
    }
    if (found.size() != std::size(tracks)) {
        if (found.empty())
            throw std::runtime_error("This copy does not match the Japanese Rev A Saturn disc. Choose "
                                     "Soukyuu Gurentai, disc T-10616G V2.000.");
        int missing = 1;
        while (found.count(missing))
            ++missing;
        throw std::runtime_error(
            "Found " + std::to_string(found.size()) + " of 52 tracks. Track " + std::to_string(missing) +
            " is missing or different. Keep every original track together and choose the folder again.");
    }
    if (progress.cancel)
        throw std::runtime_error("Import cancelled.");
    {
        std::ofstream cue(temporary / "game.cue", std::ios::binary);
        cue << cue_text();
        cue.close();
        if (!cue)
            throw std::runtime_error("Could not save the disc information.");
    }
    fs::create_directories(library);
    // Every published track has the same verified content, including during a retry.
    for (const auto &t : tracks)
        fs::rename(temporary / name(t.number), library / name(t.number));
    fs::rename(temporary / "game.cue", library / "game.cue");
}
