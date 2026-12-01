// Read only the three SLPS-01172 files needed by the two Sega editions.
#include "ps_disc.h"
#include <algorithm>
#include <array>
#include <cctype>
#include <cstring>
#include <fstream>
#include <random>
#include <sstream>
#include <stdexcept>
#include <vector>

namespace fs = std::filesystem;
namespace {
using Bytes = std::vector<uint8_t>;
using Error = std::runtime_error;
constexpr char wrong_disc[] = "Choose Soukyugurentai: Oubushutsugeki for PlayStation (Japan, SLPS-01172).";
constexpr uint8_t english[] = {
#include "oubu_english.inc"
};

uint32_t le16(const Bytes &b, size_t i) { return b.at(i) | uint32_t(b.at(i + 1)) << 8; }
uint32_t le32(const Bytes &b, size_t i) { return le16(b, i) | le16(b, i + 2) << 16; }
void be16(Bytes &b, unsigned value) { b.push_back(uint8_t(value >> 8)); b.push_back(uint8_t(value)); }
std::string lower(std::string s) {
    for (auto &c : s) c = char(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

struct Track { fs::path path; uint64_t first = 0; };
Track data_track(const fs::path &selected) {
    if (!fs::is_regular_file(selected)) throw Error("Choose a PS1 ISO, CUE or data BIN file.");
    if (lower(selected.extension().string()) != ".cue") return {selected};
    if (fs::file_size(selected) > 1024 * 1024) throw Error("Choose a PlayStation CUE sheet or disc image.");
    std::ifstream sheet(selected);
    std::string line, file;
    bool data = false;
    while (std::getline(sheet, line)) {
        std::istringstream row(line);
        std::string key;
        row >> key;
        if (key.compare(0, 3, "\xef\xbb\xbf") == 0) key.erase(0, 3);
        key = lower(key);
        if (key == "file") {
            row >> std::ws;
            if (row.peek() == '"') { row.get(); std::getline(row, file, '"'); }
            else row >> file;
        } else if (key == "track") {
            unsigned number;
            std::string mode;
            if (!(row >> number >> mode) || number != 1) break;
            data = lower(mode).find("mode") == 0;
        } else if (key == "index" && data && !file.empty()) {
            unsigned index, minutes, seconds, frames;
            char a, b;
            if (!(row >> index >> minutes >> a >> seconds >> b >> frames) || index != 1 ||
                a != ':' || b != ':' || seconds >= 60 || frames >= 75) continue;
            std::replace(file.begin(), file.end(), '\\', '/');
            auto track = selected.parent_path() / fs::u8path(file);
            if (!fs::is_regular_file(track)) throw Error("Keep the data BIN beside its PlayStation CUE.");
            return {track, (uint64_t(minutes) * 60 + seconds) * 75 + frames};
        }
    }
    throw Error("Choose the PS1 ISO, or the CUE that names the first data track.");
}

struct Entry { uint32_t sector, size; };
class Image {
    std::ifstream stream;
    uint64_t first;
    unsigned stride = 2048, offset = 0;
    Entry root{};
    Bytes read(uint32_t sector, uint32_t count) {
        Bytes result(count);
        for (size_t i = 0; i < count; i += 2048) {
            stream.seekg(std::streamoff((first + sector + i / 2048) * stride + offset));
            if (!stream.read(reinterpret_cast<char *>(result.data() + i), std::min<size_t>(2048, count - i)))
                throw Error("Incomplete PlayStation data track. Choose the full ISO or BIN/CUE.");
        }
        return result;
    }
public:
    explicit Image(Track track) : stream(track.path, std::ios::binary), first(track.first) {
        if (!stream) throw Error("Cannot open the PS1 image. Keep the data BIN beside its CUE.");
        for (auto layout : {std::pair{2048u, 0u}, {2352u, 24u}, {2352u, 16u}}) {
            stride = layout.first; offset = layout.second;
            stream.clear();
            auto pvd = read(16, 2048);
            if (!std::memcmp(pvd.data(), "\1CD001\1", 7)) {
                root = {le32(pvd, 158), le32(pvd, 166)};
                return;
            }
        }
        throw Error(wrong_disc);
    }
    bool playstation() {
        auto pvd = read(16, 2048);
        return !std::memcmp(pvd.data() + 8, "PLAYSTATION", 11);
    }
    Bytes donor(std::initializer_list<const char *> names, unsigned size, const char *hash) {
        Entry entry = root;
        for (auto name : names) {
            if (!entry.size || entry.size > 1024 * 1024) throw Error(wrong_disc);
            auto directory = read(entry.sector, entry.size);
            bool found = false;
            for (size_t i = 0; i < directory.size();) {
                size_t length = directory[i];
                if (!length) { i = (i / 2048 + 1) * 2048; continue; }
                if (length < 34 || i + length > directory.size() || directory[i + 32] > length - 33)
                    throw Error(wrong_disc);
                std::string id(reinterpret_cast<const char *>(directory.data() + i + 33), directory[i + 32]);
                id = id.substr(0, id.find(';'));
                if (id == name) { entry = {le32(directory, i + 2), le32(directory, i + 10)}; found = true; break; }
                i += length;
            }
            if (!found) throw Error(wrong_disc);
        }
        if (entry.size != size) throw Error(wrong_disc);
        auto bytes = read(entry.sector, entry.size);
        if (disc::sha1(bytes.data(), bytes.size()) != hash) throw Error(wrong_disc);
        return bytes;
    }
};

Bytes flight(const Bytes &art) {
    Bytes ship(80 * 1600);
    for (unsigned f = 0; f < 80; ++f) {
        const size_t at = 44 + f * 16, data = le32(art, at);
        const int w = le16(art, at + 8), h = le16(art, at + 10);
        const int x0 = (40 - w) / 2 + int16_t(le16(art, at + 12));
        const int y0 = (41 - h) / 2 + int16_t(le16(art, at + 14));
        for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x)
            ship.at(f * 1600 + (y + y0) * 40 + x + x0) = (art.at(data + (y * w + x) / 2) >> (4 * (x % 2))) & 15;
    }
    for (unsigned c = 1; c < 16; ++c) be16(ship, le16(art, 12 + 2 * c) | 0x8000);
    return ship;
}

Bytes weapons(const Bytes &ac) {
    Bytes result;
    constexpr unsigned base = 0x800c66c0;
    for (unsigned i = 0; i < 27; ++i) {
        auto v = le32(ac, 0x800c7150 - base + 4 * i);
        be16(result, v >> 16); be16(result, v);
    }
    for (unsigned i = 0; i < 18; ++i) be16(result, le16(ac, 0x800c7584 - base + i * 2));
    for (unsigned i = 0; i < 8; ++i) be16(result, le16(ac, 0x800c7368 - base + i * 2) | 0x8000);
    return result;
}

// Each selector TIM is split into 8 KiB blocks. Type 0x74 substitutes
// byte pairs before the literal, run-length and 2 KiB back-reference codes.
Bytes texture(const Bytes &data, size_t pos, size_t required) {
    Bytes out;
    while (out.size() < required) {
        auto type = data.at(pos++);
        if (type != 0x73 && type != 0x74) throw Error("Unexpected PS1 texture encoding.");
        std::array<int, 256> pairs;
        pairs.fill(-1);
        if (type == 0x74) {
            unsigned count = data.at(pos++);
            size_t keys = pos;
            pos += count;
            for (unsigned i = 0; i < count; ++i, pos += 2) pairs[data.at(keys + i)] = le16(data, pos);
        }
        int pending = -1;
        auto next = [&]() -> unsigned {
            if (pending >= 0) { unsigned n = pending; pending = -1; return n; }
            unsigned n = data.at(pos++);
            int pair = pairs[n];
            if (pair < 0) return n;
            pending = pair >> 8;
            return pair & 255;
        };
        const size_t start = out.size();
        while (unsigned code = next()) {
            if (code == 0x7e || code == 0x7f) {
                unsigned length = next();
                length = code == 0x7e ? length + 4 : length + (next() << 8);
                out.insert(out.end(), length, uint8_t(next()));
            } else if (code & 0x80) {
                const unsigned back = ((code & 7) << 8) + next() + 1;
                for (unsigned i = 0; i < ((code >> 3) & 15) + 3; ++i)
                    out.push_back(out.size() - start < back ? 0 : out[out.size() - back]);
            } else {
                for (unsigned i = 0; i < code; ++i) out.push_back(uint8_t(next()));
            }
            if (out.size() - start > 8192) throw Error("Invalid PS1 texture block.");
        }
        if (out.size() == start) throw Error("Empty PS1 texture block.");
    }
    return out;
}

Bytes selector(const Bytes &data) {
    const auto ship = texture(data, 0x8c64, 16000);
    const auto card = texture(data, 0x18af4, 28384);
    const auto name = texture(data, 0x1b7ac, 96 + 240 * 128);
    Bytes out;
    for (auto tim : {&ship, &card}) {
        out.insert(out.end(), tim->begin() + 20, tim->begin() + 532);
        out.insert(out.end(), tim->begin() + 544, tim->end());
    }
    out.insert(out.end(), 320, 0); // The 87-line portrait occupies an 88-line cell.
    for (unsigned y = 208; y < 240; ++y) for (unsigned x = 2; x < 74; ++x) {
        const auto v = name.at(96 + y * 128 + x);
        out.push_back(v & 15); out.push_back(v >> 4);
    }
    out.insert(out.end(), std::begin(english), std::end(english));
    out.insert(out.end(), name.begin() + 20, name.begin() + 52);
    return out;
}

struct Asset { const char *name; unsigned size; const char *hash; };
constexpr Asset files[] = {
    {"oubu.bin",128030,"1746183261890fc59d944a4f678c3683f277a971"},
    {"oubu-web.bin",160,"5b5b85f673607273b7b40a8d306bbb5a4f97503e"},
    {"oubu-select.bin",73072,"c32b8d70a51ac62f6f2607ed5a1950b3352f7555"}
};
}

bool ps_disc::recognizes(const fs::path &path) {
    auto ext = lower(path.extension().string());
    if (ext == ".iso") return true;
    if (ext != ".cue" && ext != ".bin") return false;
    try { return Image(data_track(path)).playstation(); }
    catch (const std::exception &) { return false; }
}

bool ps_disc::installed(const fs::path &dir) {
    for (const auto &file : files) {
        std::error_code ec;
        if (fs::file_size(dir / file.name, ec) != file.size || ec) return false;
        std::ifstream in(dir / file.name, std::ios::binary);
        Bytes b(file.size);
        if (!in.read(reinterpret_cast<char *>(b.data()), b.size()) || disc::sha1(b.data(), b.size()) != file.hash) return false;
    }
    return true;
}

void ps_disc::import(const fs::path &source, const fs::path &dest, disc::Progress &progress) {
    Image image(data_track(source));
    auto check = [&] { if (progress.cancel) throw Error("Import cancelled."); };
    check();
    auto ship = flight(image.donor({"X_01","ZIKI_03.AM"},33704,"e01f3c839d9235b9b7ec77b085a91bddddd72dcf"));
    progress.tracks = 1; check();
    auto web = weapons(image.donor({"BIN","AC.BIN"},337904,"573d8d99b9cc0f207eee47c94ae446c13767cf90"));
    progress.tracks = 2; check();
    auto card = selector(image.donor({"SUZU","GRABIN","SEL_G.BIN"},121828,"e26b28957f9277c87b3c29edf49b638909bd8f9a"));
    std::array<const Bytes *,3> outputs{&ship,&web,&card};
    fs::create_directories(dest.parent_path());
    auto staging = dest.parent_path() / ("ps1-import-" + std::to_string(std::random_device{}()));
    if (!fs::create_directory(staging)) throw Error("Please retry the PS1 import.");
    struct Cleanup { fs::path dir; ~Cleanup() { std::error_code ec; fs::remove_all(dir, ec); } } cleanup{staging};
    for (unsigned i = 0; i < 3; ++i) {
        auto &bytes = *outputs[i];
        std::ofstream out(staging / files[i].name, std::ios::binary);
        out.write(reinterpret_cast<const char *>(bytes.data()), bytes.size());
        out.close();
        if (!out) throw Error("Cannot save the ship files. Check folder access and free space.");
    }
    if (!installed(staging)) throw Error("The extracted Obu files did not match the supported disc.");
    check();
    std::error_code ec;
    fs::rename(staging, dest, ec);
    if (ec && !installed(dest)) {
        // Repair only our three files. Each rename publishes verified data.
        // Concurrent imports always produce identical bytes.
        fs::create_directories(dest);
        for (const auto &file : files) {
            auto old = dest / file.name, replacement = staging / file.name;
            auto previous = staging / (std::string(file.name) + ".previous");
            if (fs::exists(old)) {
                if (!fs::is_regular_file(old)) throw Error("Cannot replace a ship file. Check the PS1 import folder.");
                fs::rename(old, previous, ec);
                if (ec && fs::exists(old)) {
                    if (installed(dest)) break;
                    throw Error("Cannot replace the existing ship files. Please retry the import.");
                }
            }
            fs::rename(replacement, old, ec);
            if (ec && !fs::exists(old)) {
                if (fs::exists(previous)) fs::rename(previous, old);
                throw Error("Cannot save the ship files. Please retry the import.");
            }
        }
        if (!installed(dest)) throw Error("Could not finish saving the ship files. Please retry the import.");
    }
    progress.tracks = 3;
}
