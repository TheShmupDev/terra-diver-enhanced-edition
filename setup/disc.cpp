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
#include <memory>
#include <libchdr/chd.h>

namespace fs = std::filesystem;
namespace {
struct Track {
    int number;
    uint64_t size;
    const char *mode;
    int index;
    const char *sha1;
};
const std::vector<Track> saturn_tracks = {
#include "tracks.inc"
};
const std::vector<Track> ps_tracks = {
#include "ps-tracks.inc"
};
constexpr auto ps_boot = "SLPS_011.72";
constexpr size_t ps_boot_size = 256000;
constexpr uint64_t ps_boot_lba = 116438; // ISO9660 extent in the verified SLPS-01172 data track.
std::string extension(const fs::path &p) {
    auto s = p.extension().u8string();
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return char(std::tolower(c)); });
    return s;
}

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
std::string cue_text(const std::vector<Track> &tracks) {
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
    }
    out.close();
    if (!out)
        throw std::runtime_error(
            "The game files could not be saved. Check the available storage and try again.");
    return hash.finish();
}
void ps_executable(const fs::path &folder) {
    std::ifstream data(folder / name(1), std::ios::binary);
    std::ofstream exe(folder / ps_boot, std::ios::binary);
    std::array<char, 2048> sector;
    data.seekg(ps_boot_lba * 2352 + 24);
    for (size_t offset = 0; offset < ps_boot_size; offset += sector.size()) {
        if (!data.read(sector.data(), sector.size()) || !exe.write(sector.data(), sector.size()))
            throw std::runtime_error("Could not extract the PlayStation boot program.");
        data.seekg(2352 - sector.size(), std::ios::cur);
    }
    exe.close();
    if (!exe) throw std::runtime_error("Could not save the PlayStation boot program.");
}

void ps_chd(const fs::path &path, const fs::path &folder, disc::Progress &progress) {
#ifdef _WIN32
    auto *raw = _wfopen(path.c_str(), L"rb");
#else
    auto *raw = std::fopen(path.c_str(), "rb");
#endif
    std::unique_ptr<FILE, decltype(&std::fclose)> file(raw, std::fclose);
    chd_file *handle = nullptr;
    if (!file || chd_open_file(file.get(), CHD_OPEN_READ, nullptr, &handle) != CHDERR_NONE)
        throw std::runtime_error("Cannot open the CHD. Choose the complete PlayStation disc SLPS-01172.");
    std::unique_ptr<chd_file, decltype(&chd_close)> chd(handle, chd_close);
    const auto *h = chd_get_header(handle);
    constexpr unsigned unit = 2448, sector = 2352;
    if (h->unitbytes != unit || !h->hunkbytes || h->hunkbytes % unit || h->hunkbytes > 16*1024*1024)
        throw std::runtime_error("Expected a raw CD image of SLPS-01172.");
    std::vector<uint8_t> block(h->hunkbytes);
    const auto per_hunk = h->hunkbytes / unit;
    uint32_t frame = 0, cached = UINT32_MAX;
    for (const auto &t : ps_tracks) {
        char meta[256]{}, type[32]{}, sub[32]{};
        int number = 0, frames = 0;
        auto read_meta = [&](uint32_t tag) {
            return chd_get_metadata(handle, tag, t.number-1, meta, sizeof(meta)-1, nullptr, nullptr, nullptr);
        };
        if ((read_meta(CDROM_TRACK_METADATA2_TAG) != CHDERR_NONE && read_meta(CDROM_TRACK_METADATA_TAG) != CHDERR_NONE) ||
            std::sscanf(meta, "TRACK:%d TYPE:%31s SUBTYPE:%31s FRAMES:%d", &number, type, sub, &frames) != 4 ||
            number != t.number || frames != int(t.size / sector))
            throw std::runtime_error("This CHD does not match the Japanese PlayStation disc SLPS-01172.");
        std::ofstream out(folder / name(t.number), std::ios::binary);
        Sha1 hash;
        std::array<uint8_t, sector> audio;
        for (int n = 0; n < frames; ++n) {
            uint32_t index = (frame + n) / per_hunk;
            if (index != cached) {
                if (progress.cancel) throw std::runtime_error("Import cancelled.");
                if (chd_read(handle, index, block.data()) != CHDERR_NONE)
                    throw std::runtime_error("The CHD contains an unreadable block.");
                cached = index;
            }
            const uint8_t *bytes = block.data() + (frame + n) % per_hunk * unit;
            if (t.number != 1) {
                for (unsigned i = 0; i < sector; i += 2) {
                    audio[i] = bytes[i+1];
                    audio[i+1] = bytes[i];
                }
                bytes = audio.data();
            }
            hash.add(bytes, sector);
            if (!out.write(reinterpret_cast<const char *>(bytes), sector))
                throw std::runtime_error("Cannot save the PlayStation disc. Check available storage.");
        }
        out.close();
        if (!out || hash.finish() != t.sha1)
            throw std::runtime_error("PlayStation track " + std::to_string(t.number) + " does not match SLPS-01172.");
        frame += (frames + 3) / 4 * 4;
        progress.tracks = t.number;
    }
}
} // namespace
std::string disc::sha1(const uint8_t *bytes, size_t length) {
    Sha1 hash;
    hash.add(bytes, length);
    return hash.finish();
}
bool disc::looks_like_playstation(const fs::path &selected) {
    if (extension(selected) == ".chd") return true;
    std::error_code ec;
    const auto folder = fs::is_directory(selected, ec) ? selected : selected.parent_path();
    if (extension(selected) == ".cue") {
        std::ifstream cue(selected);
        for (std::string line; std::getline(cue, line);) {
            if (line.find("MODE2/2352") != line.npos) return true;
            if (line.find("MODE1/") != line.npos) return false;
        }
    }
    if (fs::is_regular_file(selected, ec) && fs::file_size(selected, ec) == ps_tracks.front().size) return true;
    for (const auto &f : fs::directory_iterator(folder, ec)) {
        if (f.is_regular_file(ec) && extension(f.path()) == ".bin" && f.file_size(ec) == ps_tracks.front().size) return true;
    }
    return false;
}
bool disc::installed(const fs::path &library, Version version) {
    const auto &tracks = version == Version::PlayStation ? ps_tracks : saturn_tracks;
    std::error_code ec;
    for (const auto &t : tracks)
        if (fs::file_size(library / name(t.number), ec) != t.size || ec)
            return false;
    if (version == Version::PlayStation && fs::file_size(library / ps_boot, ec) != ps_boot_size) return false;
    const auto cue = cue_text(tracks);
    if (fs::file_size(library / "game.cue", ec) != cue.size() || ec)
        return false;
    std::ifstream in(library / "game.cue", std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in), {}) == cue;
}
void disc::import(const fs::path &selected, const fs::path &library, Progress &progress, Version version) {
    const bool ps = version == Version::PlayStation;
    const auto &tracks = ps ? ps_tracks : saturn_tracks;
    fs::path source = selected;
    if (!fs::exists(source))
        throw std::runtime_error(
            "Location not found. Choose your game folder.");
    bool folder = fs::is_directory(source);
    auto ext = extension(source);
    const bool chd = ps && !folder && ext == ".chd";
    if (!folder && !chd && ext != ".cue" && ext != ".bin" && ext != ".img")
        throw std::runtime_error(ps ? "Choose a PlayStation CHD or CUE/BIN disc." : "Choose the Saturn BIN folder.");
    uint64_t total = 0;
    for (const auto &t : tracks)
        total += t.size;
    std::vector<fs::path> candidates;
    if (chd || (!folder && ext != ".cue" && fs::file_size(source) == total))
        candidates.push_back(source);
    else if (ps && !folder && ext == ".cue") {
        std::ifstream cue(source);
        for (std::string line; std::getline(cue, line);) {
            std::istringstream fields(line);
            std::string tag, file;
            fields >> tag;
            std::transform(tag.begin(), tag.end(), tag.begin(), [](unsigned char c) { return char(std::toupper(c)); });
            if (tag != "FILE") continue;
            if (!(fields >> std::quoted(file))) throw std::runtime_error("Cannot read a FILE entry in the PlayStation CUE.");
            auto track = source.parent_path() / fs::u8path(file);
            if (!fs::is_regular_file(track)) throw std::runtime_error("Missing PlayStation track: " + file);
            candidates.push_back(track);
        }
    } else {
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
        throw std::runtime_error("No BIN tracks here. Choose the folder containing your disc tracks.");
    fs::create_directories(library.parent_path());
    std::random_device rng;
    fs::path temporary;
    do {
        temporary = library.parent_path() / ("import-" + std::to_string(rng()));
    } while (!fs::create_directory(temporary));
    Scratch scratch{temporary};
    std::set<int> found;
    if (chd) {
        ps_chd(source, temporary, progress);
        candidates.clear();
        for (const auto &t : tracks) found.insert(t.number);
    }
    for (const auto &path : candidates) {
        if (found.size() == tracks.size())
            break;
        const auto length = fs::file_size(path);
        std::ifstream in(path, std::ios::binary);
        if (length == total) {
            for (const auto &t : tracks) {
                if (copy_hash(in, t.size, temporary / "candidate", progress) != t.sha1)
                    break;
                fs::rename(temporary / "candidate", temporary / name(t.number));
                found.insert(t.number);
                progress.tracks = int(found.size());
            }
        } else {
            if (std::none_of(std::begin(tracks), std::end(tracks),
                             [&](auto &t) { return t.size == length && !found.count(t.number); }))
                continue;
            auto hash = copy_hash(in, length, temporary / "candidate", progress);
            for (const auto &t : tracks)
                if (hash == t.sha1) {
                    if (found.insert(t.number).second) {
                        fs::rename(temporary / "candidate", temporary / name(t.number));
                        progress.tracks = int(found.size());
                    }
                    break;
                }
        }
    }
    if (found.size() != tracks.size()) {
        if (found.empty())
            throw std::runtime_error(ps ? "This copy does not match the Japanese PlayStation disc SLPS-01172." : "This copy does not match the Japanese Rev A Saturn disc. Choose "
                                     "Soukyuu Gurentai, disc T-10616G V2.000.");
        int missing = 1;
        while (found.count(missing))
            ++missing;
        throw std::runtime_error(
            "Found " + std::to_string(found.size()) + " of " + std::to_string(tracks.size()) + " tracks. Track " + std::to_string(missing) +
            " is missing or different. Keep every original track together and choose the folder again.");
    }
    if (progress.cancel)
        throw std::runtime_error("Import cancelled.");
    if (ps) ps_executable(temporary);
    {
        std::ofstream cue(temporary / "game.cue", std::ios::binary);
        cue << cue_text(tracks);
        cue.close();
        if (!cue)
            throw std::runtime_error("Could not save the disc information.");
    }
    fs::create_directories(library);
    // Every published track has the same verified content, including during a retry.
    for (const auto &t : tracks)
        fs::rename(temporary / name(t.number), library / name(t.number));
    if (ps) fs::rename(temporary / ps_boot, library / ps_boot);
    fs::rename(temporary / "game.cue", library / "game.cue");
}
