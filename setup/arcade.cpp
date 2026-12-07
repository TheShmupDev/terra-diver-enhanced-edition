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
}
void arcade::Files::select(const fs::path &source) {
    if (!fs::exists(source)) throw std::runtime_error("Location not found.");
    const bool selected_folder = fs::is_directory(source);
    auto folder = selected_folder ? source : source.parent_path();
    if (folder.empty()) folder = ".";
    const auto selected_name = lower(source.filename().u8string());
    if (!selected_folder && (!fs::is_regular_file(source) ||
            (selected_name != "sokyugrt.zip" && selected_name != "stvbios.zip")))
        throw std::runtime_error("Choose sokyugrt.zip (game ROM) or stvbios.zip (Japanese BIOS).");
    if (selected_folder && arcade::installed(folder)) { prepared = folder; return; }

    // Separate selections are allowed. The explicitly chosen file takes priority.
    fs::path selected_game, selected_bios;
    for (const auto &item : fs::directory_iterator(folder)) {
        if (!item.is_regular_file()) continue;
        const auto name = lower(item.path().filename().u8string());
        if (name == "sokyugrt.zip") selected_game = item.path();
        if (name == "stvbios.zip") selected_bios = item.path();
    }
    if (!selected_folder && selected_name == "sokyugrt.zip") selected_game = source;
    if (!selected_folder && selected_name == "stvbios.zip") selected_bios = source;
    if (selected_game.empty() && selected_bios.empty())
        throw std::runtime_error("Choose a folder containing sokyugrt.zip (game ROM) and stvbios.zip (Japanese BIOS).");
    prepared.clear();
    if (!selected_game.empty()) game = std::move(selected_game);
    if (!selected_bios.empty()) bios = std::move(selected_bios);
}
bool arcade::installed(const fs::path &folder) {
    std::error_code ec;
    for (const auto &im : images)
        if (fs::file_size(folder / im.name, ec) != im.size || ec) return false;
    return true;
}
void arcade::import(const Files &src, const fs::path &dest, disc::Progress &progress) {
    std::array<Bytes, 3> data;
    if (!src.prepared.empty()) {
        for (size_t i = 0; i < data.size(); ++i) data[i] = read_file(src.prepared / images[i].name, images[i].size);
    } else {
        Zip game(src.game), bios(src.bios);
        auto program = game.chip("fpr19188.13", 0x100000);
        auto &cart = data[0];
        cart.reserve(images[0].size);
        cart.resize(0x400000, 0xff);
        for (size_t i = 0; i < program.size(); ++i) cart[2 * i + 1] = program[i];
        std::copy(program.begin(), program.end(), cart.begin() + 0x200000);
        std::copy(program.begin(), program.end(), cart.begin() + 0x300000);
        constexpr const char *graphics[] = {"mpr19189.2", "mpr19190.3", "mpr19191.4", "mpr19192.5"};
        for (int i = 0; i < 4; ++i) {
            check(progress);
            auto chip = game.chip(graphics[i], i == 3 ? 0x200000 : 0x400000);
            swap_words(chip);
            cart.insert(cart.end(), chip.begin(), chip.end());
        }
        data[1] = bios.chip("epr-20091.ic8", 0x80000);
        swap_words(data[1]);
        data[2] = cabinet(program);
    }
    fs::create_directories(dest.parent_path());
    std::random_device rng;
    fs::path staging;
    do { staging = dest.parent_path() / ("arcade-import-" + std::to_string(rng())); } while (!fs::create_directory(staging));
    Temporary scratch{staging};
    for (size_t i = 0; i < data.size(); ++i) {
        check(progress);
        const auto &im = images[i];
        if (data[i].size() != im.size || disc::sha1(data[i].data(), data[i].size()) != im.sha1)
            throw std::runtime_error(i == 1 ? "Choose the Japanese ST-V BIOS." : "Choose the original sokyugrt arcade set.");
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
