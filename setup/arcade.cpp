#include "arcade.h"
#include <miniz.h>
#include <algorithm>
#include <array>
#include <cctype>
#include <fstream>
#include <random>
#include <stdexcept>
#include <utility>
#include <vector>

namespace fs = std::filesystem;
namespace {
using Bytes = std::vector<uint8_t>;
struct Image {
    const char *name;
    size_t size;
    const char *sha1;
};
constexpr Image images[] = {
    {"cartridge.bin", 0x1200000, "ff99ddeefdf58115a7138328c7b15cd5549ad8ef"},
    {"firmware.bin", 0x80000, "0156a19dd8b6b89b99f0358232d47917fb630e0d"},
    {"cabinet.bin", 128, "74f3af68207fd9437e5baa02694d3b2f6e339927"},
};
std::string lower(std::string name) {
    for (auto &c : name) c = char(std::tolower(static_cast<unsigned char>(c)));
    return name;
}
Bytes read_file(const fs::path &path, size_t limit) {
    std::ifstream in(path, std::ios::binary | std::ios::ate);
    auto size = in.tellg();
    if (!in || size <= 0 || size > std::streamoff(limit))
        throw std::runtime_error("Cannot read " + path.filename().u8string() + ".");
    Bytes data(static_cast<size_t>(size));
    in.seekg(0);
    if (!in.read(reinterpret_cast<char *>(data.data()), size))
        throw std::runtime_error("Cannot read " + path.filename().u8string() + ".");
    return data;
}
class Zip {
    Bytes file;
    mz_zip_archive archive{};
public:
    explicit Zip(const fs::path &path) : file(read_file(path, 128 * 1024 * 1024)) {
        if (!mz_zip_reader_init_mem(&archive, file.data(), file.size(), 0))
            throw std::runtime_error("Invalid ZIP: " + path.filename().u8string());
    }
    ~Zip() { mz_zip_reader_end(&archive); }
    Bytes chip(const char *name, size_t size) {
        int index = -1;
        for (mz_uint i = 0; i < mz_zip_reader_get_num_files(&archive); ++i) {
            mz_zip_archive_file_stat entry{};
            if (!mz_zip_reader_file_stat(&archive, i, &entry)) throw std::runtime_error("Damaged ZIP.");
            std::string path(entry.m_filename);
            if (lower(path.substr(path.find_last_of("/\\") + 1)) != name) continue;
            if (index >= 0 || entry.m_uncomp_size != size) throw std::runtime_error(std::string("Wrong chip: ") + name);
            index = int(i);
        }
        if (index < 0) throw std::runtime_error(std::string("Missing chip: ") + name);
        Bytes data(size);
        if (!mz_zip_reader_extract_to_mem(&archive, mz_uint(index), data.data(), size, 0))
            throw std::runtime_error(std::string("Damaged chip: ") + name);
        return data;
    }
};
void swap_words(Bytes &data) {
    for (size_t i = 0; i < data.size(); i += 2) std::swap(data[i], data[i + 1]);
}
Bytes cabinet(const Bytes &program) {
    Bytes data(128, 0xff);
    std::copy_n("SEGA", 4, data.begin());
    constexpr uint8_t defaults[] = {0,0,0,1,1,0,1,1,0,0,0,0,0,8,8,0xfd};
    std::copy_n(defaults, 16, data.begin() + 0xc);
    std::copy_n(program.begin() + 0xf40, 2, data.begin() + 0x1c);
    std::copy_n(program.begin() + 0xf48, 8, data.begin() + 0x1e);
    uint16_t crc = 0x5a81;
    for (size_t i = 0xc; i < 0x42; ++i) {
        crc ^= uint16_t(data[i]) << 8;
        for (int bit = 0; bit < 8; ++bit) crc = (crc << 1) ^ ((crc & 0x8000) ? 0x1021 : 0);
    }
    crc ^= 0xffff;
    data[8] = uint8_t(crc >> 8);
    data[9] = uint8_t(crc);
    std::copy_n(data.begin() + 8, 0x3c, data.begin() + 0x44);
    return data;
}
void check(disc::Progress &p) {
    if (p.cancel) throw std::runtime_error("Import cancelled.");
}
struct Temporary {
    fs::path path;
    ~Temporary() { std::error_code ec; fs::remove_all(path, ec); }
};
// Both initial selection and final installation use the original strict hashes.
using Images = std::array<Bytes, 3>;
void require_image(const Bytes &data, size_t i) {
    const auto &im = images[i];
    if (data.size() != im.size || disc::sha1(data.data(), data.size()) != im.sha1)
        throw std::runtime_error(i == 1 ? "Choose the Japanese ST-V BIOS." : "Choose the original sokyugrt arcade set.");
}
void read_game(const fs::path &path, Images &data, disc::Progress *progress = nullptr) {
    Zip game(path);
    auto program = game.chip("fpr19188.13", 0x100000);
    auto &cart = data[0];
    cart.reserve(images[0].size);
    cart.resize(0x400000, 0xff);
    for (size_t i = 0; i < program.size(); ++i) cart[2 * i + 1] = program[i];
    std::copy(program.begin(), program.end(), cart.begin() + 0x200000);
    std::copy(program.begin(), program.end(), cart.begin() + 0x300000);
    constexpr const char *graphics[] = {"mpr19189.2", "mpr19190.3", "mpr19191.4", "mpr19192.5"};
    for (int i = 0; i < 4; ++i) {
        if (progress) check(*progress);
        auto chip = game.chip(graphics[i], i == 3 ? 0x200000 : 0x400000);
        swap_words(chip);
        cart.insert(cart.end(), chip.begin(), chip.end());
    }
    data[2] = cabinet(program);
}
Bytes read_bios(const fs::path &path) {
    Zip bios(path);
    auto image = bios.chip("epr-20091.ic8", 0x80000);
    swap_words(image);
    return image;
}
void verify_zip(const fs::path &path, arcade::ZipKind kind) {
    if (kind == arcade::ZipKind::Bios) {
        require_image(read_bios(path), 1);
    } else {
        Images data;
        read_game(path, data);
        require_image(data[0], 0);
        require_image(data[2], 2);
    }
}

}
static setup::media::FileStamp stamped_zip(const fs::path& path, arcade::ZipKind kind) {
    const auto before = setup::media::stamp(path);
    verify_zip(path, kind);
    if (!before || setup::media::stamp(path) != before)
        throw std::runtime_error("The ZIP changed during verification. Choose it again.");
    return *before;
}

void arcade::Files::select(const fs::path &source, ZipKind kind) {
    if (!fs::exists(source)) throw std::runtime_error("Location not found.");
    const bool selected_folder = fs::is_directory(source);
    const auto selected_name = lower(source.filename().u8string());
    std::optional<setup::media::FileStamp> explicit_stamp;
    if (kind == ZipKind::Bios && selected_name != "stvbios.zip")
        throw std::runtime_error("Choose stvbios.zip (Japanese ST-V BIOS).");
    if (kind == ZipKind::Game && selected_name != "sokyugrt.zip")
        throw std::runtime_error("Choose sokyugrt.zip (Arcade game).");
    if (kind != ZipKind::Auto || !selected_folder) {
        if (!fs::is_regular_file(source) || (selected_name != "sokyugrt.zip" && selected_name != "stvbios.zip"))
            throw std::runtime_error("Choose sokyugrt.zip (game ROM) or stvbios.zip (Japanese BIOS).");
        kind = selected_name == "stvbios.zip" ? ZipKind::Bios : ZipKind::Game;
        explicit_stamp = stamped_zip(source, kind);
    } else if (arcade::installed(source)) {
        prepared = source;
        return;
    }

    // An explicit choice wins. Do not replace a previous selection, or even
    // report a sibling as selected, until the sibling passes full validation.
    auto selected = *this;
    selected.prepared.clear();
    if (kind == ZipKind::Bios) { selected.bios = source; selected.bios_stamp = explicit_stamp; }
    if (kind == ZipKind::Game) { selected.game = source; selected.game_stamp = explicit_stamp; }
    if (!selected.complete()) {
        auto folder = selected_folder ? source : source.parent_path();
        if (folder.empty()) folder = ".";
        std::error_code ec;
        for (fs::directory_iterator it(folder, ec), end; !ec && it != end; it.increment(ec)) {
            const auto name = lower(it->path().filename().u8string());
            const auto sibling = name == "stvbios.zip" ? ZipKind::Bios :
                                 name == "sokyugrt.zip" ? ZipKind::Game : ZipKind::Auto;
            if (sibling == ZipKind::Auto) continue;
            auto &slot = sibling == ZipKind::Bios ? selected.bios : selected.game;
            std::error_code status;
            if (!slot.empty() || !it->is_regular_file(status)) continue;
            try {
                const auto verified = stamped_zip(it->path(), sibling);
                slot = it->path();
                (sibling == ZipKind::Bios ? selected.bios_stamp : selected.game_stamp) = verified;
            } catch (const std::runtime_error &) {
                // A wrong-region, renamed or damaged sibling is not selected.
            }
            if (selected.complete()) break;
        }
    }
    if (selected_folder && selected.game.empty() && selected.bios.empty())
        throw std::runtime_error("No valid Arcade game or BIOS ZIP found. Keep sokyugrt.zip and stvbios.zip zipped.");
    *this = std::move(selected);
}
bool arcade::installed(const fs::path &folder) {
    std::error_code ec;
    for (const auto &im : images)
        if (fs::file_size(folder / im.name, ec) != im.size || ec) return false;
    return true;
}
std::optional<setup::media::LibraryStamp> arcade::installed_stamp(const fs::path& library) {
    setup::media::LibraryStamp files;
    for (const auto& im : images) {
        const auto s = setup::media::stamp(library / im.name);
        if (!s || s->first != im.size) return {};
        files.push_back(*s);
    }
    return files;
}
bool arcade::verified(const fs::path &folder) {
    if (!installed(folder)) return false;
    try {
        for (size_t i = 0; i < std::size(images); ++i)
            require_image(read_file(folder / images[i].name, images[i].size), i);
    } catch (const std::runtime_error &) {
        return false;
    }
    return true;
}

void arcade::import(const Files &src, const fs::path &dest, disc::Progress &progress) {
    std::array<Bytes, 3> data;
    if (!src.prepared.empty()) {
        for (size_t i = 0; i < data.size(); ++i) data[i] = read_file(src.prepared / images[i].name, images[i].size);
    } else {
        read_game(src.game, data, &progress);
        check(progress);
        data[1] = read_bios(src.bios);
    }
    fs::create_directories(dest.parent_path());
    std::random_device rng;
    fs::path staging;
    do { staging = dest.parent_path() / ("arcade-import-" + std::to_string(rng())); } while (!fs::create_directory(staging));
    Temporary scratch{staging};
    for (size_t i = 0; i < data.size(); ++i) {
        check(progress);
        const auto &im = images[i];
        require_image(data[i], i);
        std::ofstream file(staging / im.name, std::ios::binary);
        file.write(reinterpret_cast<const char *>(data[i].data()), data[i].size());
        file.close();
        if (!file) throw std::runtime_error("Cannot save arcade files. Free 25 MB and retry.");
        progress.tracks = int(i + 1);
    }
    check(progress);
    fs::create_directories(dest);
    for (const auto &im : images) fs::rename(staging / im.name, dest / im.name);
}
