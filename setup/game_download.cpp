#include "game_download.h"
#include "arcade.h"
#include "ps_disc.h"
#include "system_curl.h"
#include <miniz.h>
#include <cstdio>
#include <fstream>
#include <memory>
#include <random>
#include <vector>

namespace fs = std::filesystem;
namespace game_download {
namespace {
struct Mirror {
    const char *url;
    uint64_t bytes;
    const char *sha1;
};
struct Source {
    const char *filename;
    Mirror mirrors[3];
};
constexpr Source saturn{"saturn.zip", {
    {"https://archive.org/download/sega-saturn-redump/Soukyuu%20Gurentai%20%28Japan%29%20%28Rev%20A%29.zip",
     547377763, "d0ee5188080206f4b5b9bc54f3980be003b3cacf"},
    {"https://archive.org/download/ef_sega_stturn_redump_2374/Soukyuu%20Gurentai%20%28Japan%29%20%28Rev%20A%29.zip",
     547377763, "d0ee5188080206f4b5b9bc54f3980be003b3cacf"},
    {"https://ia800904.us.archive.org/30/items/ef_sega_stturn_redump_2374/Soukyuu%20Gurentai%20%28Japan%29%20%28Rev%20A%29.zip",
     547377763, "d0ee5188080206f4b5b9bc54f3980be003b3cacf"},
}};
constexpr Source cartridge{"sokyugrt.zip", {
    {"https://archive.org/download/mame-0.221-roms-merged/sokyugrt.zip",
     9772636, "c57471321acdae910133408aabf563a5e8f9facb"},
    {"https://mdk.cab/download/split/sokyugrt.zip",
     9772636, "c57471321acdae910133408aabf563a5e8f9facb"},
    {"https://ia600608.us.archive.org/30/items/MAME_0.224_ROMs_merged/sokyugrt.zip",
     9772636, "c57471321acdae910133408aabf563a5e8f9facb"},
}};
constexpr Source bios{"stvbios.zip", {
    {"https://archive.org/download/mame-0.221-roms-merged/stvbios.zip",
     3203164, "999ed28cfbf18103a4963b0d3797af3dcf67db05"},
    {"https://mdk.cab/download/split/stvbios.zip",
     3455065, "b14bbed4bf459439cf7e96d2f79d7adea5d31448"},
    {"https://ia600608.us.archive.org/30/items/MAME_0.224_ROMs_merged/stvbios.zip",
     3203164, "999ed28cfbf18103a4963b0d3797af3dcf67db05"},
}};
constexpr Source ps1{"playstation.zip", {
    {"https://archive.org/download/ef_Sony_PlayStation1_Redump_Collection_4of4/Soukyuu%20Gurentai%20-%20Oubu%20Shutsugeki%20%28Japan%29.zip",
     243600272, "250e31f5fc889d43db8d937d76a5354334248fc2"},
    {"https://ia801909.us.archive.org/12/items/ef_Sony_PlayStation1_Redump_Collection_4of4/Soukyuu%20Gurentai%20-%20Oubu%20Shutsugeki%20%28Japan%29.zip",
     243600272, "250e31f5fc889d43db8d937d76a5354334248fc2"},
    {"https://ia601909.us.archive.org/12/items/ef_Sony_PlayStation1_Redump_Collection_4of4/Soukyuu%20Gurentai%20-%20Oubu%20Shutsugeki%20%28Japan%29.zip",
     243600272, "250e31f5fc889d43db8d937d76a5354334248fc2"},
}};

struct Scratch {
    fs::path dir;
    ~Scratch() { std::error_code ignored; fs::remove_all(dir, ignored); }
};

void check_cancel(disc::Progress &p) {
    if (p.cancel) throw std::runtime_error("Download cancelled.");
}

// A failed remote response can be retried elsewhere. Local failures and cancellation
// propagate immediately so they never trigger another download.
bool fetch_mirror(const Mirror &mirror, const fs::path &path, uint64_t offset, disc::Progress &p, Status &s) {
    const auto executable = setup::system_curl(), size = std::to_string(mirror.bytes), out = path.u8string();
    const char *args[] = {executable.c_str(), "--disable", "--fail", "--silent", "--location",
        "--proto", "=https", "--proto-redir", "=https", "--max-redirs", "6", "--connect-timeout", "15",
        "--speed-limit", "1024", "--speed-time", "60", "--max-time", "3600", "--max-filesize",
        size.c_str(), "--output", out.c_str(), mirror.url, nullptr};
    std::unique_ptr<SDL_Process, decltype(&SDL_DestroyProcess)> process(setup::start_curl(args, false), SDL_DestroyProcess);
    if (!process) throw std::runtime_error("Could not start curl. Install curl or choose local files.");
    int result = -1;
    while (!SDL_WaitProcess(process.get(), false, &result)) {
        std::error_code ec;
        auto received = fs::file_size(path, ec);
        if (!ec) s.bytes = offset + received;
        if (p.cancel || (!ec && received > mirror.bytes)) {
            SDL_KillProcess(process.get(), true);
            SDL_WaitProcess(process.get(), true, &result);
            check_cancel(p);
            return false;
        }
        SDL_Delay(100);
    }
    check_cancel(p);
    result = setup::curl_exit_code(process.get(), result);
    if (result == 23) throw std::runtime_error("Could not save the download. Check free space and try again.");
    if (result != 0) return false;
    if (fs::file_size(path) != mirror.bytes) return false;
    s.bytes = offset + mirror.bytes;
    p.begin_bytes(mirror.bytes);
    s.phase = Phase::Verify;
    return disc::file_sha1(path, p) == mirror.sha1;
}

void fetch(const Source &source, const fs::path &dir, uint64_t remaining, disc::Progress &p, Status &s) {
    const auto offset = s.bytes.load();
    const auto path = dir / source.filename;
    for (unsigned i = 0; i < std::size(source.mirrors); ++i) {
        check_cancel(p);
        const auto &mirror = source.mirrors[i];
        s.bytes = offset;
        s.total = offset + mirror.bytes + remaining;
        s.attempt = i + 1;
        s.phase = Phase::Download;
        if (fetch_mirror(mirror, path, offset, p, s)) {
            s.bytes = offset + mirror.bytes;
            return;
        }
        fs::remove(path);
    }
    throw std::runtime_error("No source returned a verified copy of " + std::string(source.filename) +
                             ". Retry later or choose local files.");
}

struct Writer {
    std::ofstream file;
    disc::Progress &progress;
};
size_t write_entry(void *opaque, mz_uint64, const void *data, size_t size) {
    auto &w = *static_cast<Writer *>(opaque);
    if (w.progress.cancel || !w.file.write(static_cast<const char *>(data), size)) return 0;
    w.progress.bytes += size;
    return size;
}

// Both pinned disc archives have a flat set of BIN tracks and one matching CUE.
fs::path unpack(const fs::path &path, const fs::path &out, disc::Progress &p, bool data_only) {
#ifdef _WIN32
    auto raw = _wfopen(path.c_str(), L"rb");
#else
    auto raw = std::fopen(path.c_str(), "rb");
#endif
    std::unique_ptr<std::FILE, decltype(&std::fclose)> input(raw, std::fclose);
    mz_zip_archive archive{};
    if (!input || !mz_zip_reader_init_cfile(&archive, input.get(), 0, 0))
        throw std::runtime_error("Could not open the disc archive.");
    struct Reader { mz_zip_archive *archive; ~Reader() { mz_zip_reader_end(archive); } } reader{&archive};
    fs::create_directory(out);
    fs::path cue;
    struct Entry { mz_uint index; fs::path file; };
    std::vector<Entry> selected;
    uint64_t selected_bytes = 0;
    uint64_t remaining = 800ull * 1024 * 1024;
    for (mz_uint i = 0; i < mz_zip_reader_get_num_files(&archive); ++i) {
        check_cancel(p);
        mz_zip_archive_file_stat entry{};
        if (!mz_zip_reader_file_stat(&archive, i, &entry)) throw std::runtime_error("Invalid disc archive.");
        const std::string name(entry.m_filename);
        auto file = fs::u8path(name);
        if (name.find_first_of("/\\:") != name.npos || (file.extension() != ".bin" && file.extension() != ".cue") ||
            entry.m_uncomp_size > remaining)
            throw std::runtime_error("Unexpected disc archive layout.");
        remaining -= entry.m_uncomp_size;
        if (data_only && file.extension() == ".bin" &&
            name != "Soukyuu Gurentai - Oubu Shutsugeki (Japan) (Track 01).bin") continue;
        selected.push_back({i, file});
        selected_bytes += entry.m_uncomp_size;
    }
    p.begin_bytes(selected_bytes);
    for (const auto &[i, file] : selected) {
        check_cancel(p);
        if (fs::exists(out / file)) throw std::runtime_error("Duplicate disc archive entry.");
        Writer w{std::ofstream(out / file, std::ios::binary), p};
        const bool ok = mz_zip_reader_extract_to_callback(&archive, i, write_entry, &w, 0);
        w.file.close();
        check_cancel(p);
        if (!ok || !w.file) throw std::runtime_error("Could not unpack the disc. Check free space and retry.");
        if (file.extension() == ".cue") cue = file;
    }
    if (cue.empty()) throw std::runtime_error("The archive is missing its disc CUE.");
    return cue;
}
}

void install(Media media, const fs::path &home, disc::Progress &p, Status &s) {
    fs::create_directories(home);
    std::random_device random;
    fs::path dir;
    do { dir = home / ("download-" + std::to_string(random())); } while (!fs::create_directory(dir));
    Scratch cleanup{dir};
    s.bytes = 0;
    if (media == Media::Arcade) {
        fetch(cartridge, dir, bios.mirrors[0].bytes, p, s);
        fetch(bios, dir, 0, p, s);
        p.begin_bytes(0);
        s.phase = Phase::Import;
        arcade::Files files;
        files.select(dir);
        arcade::import(files, home / "stv", p);
        return;
    }
    const auto &source = media == Media::Saturn ? saturn : ps1;
    fetch(source, dir, 0, p, s);
    p.begin_bytes(0);
    s.phase = Phase::Unpack;
    const auto contents = dir / "tracks";
    const auto cue = unpack(dir / source.filename, contents, p, media == Media::PlayStation);
    fs::remove(dir / source.filename);
    check_cancel(p);
    p.begin_bytes(0);
    s.phase = Phase::Import;
    if (media == Media::Saturn)
        disc::import(contents, home / "disc", p);
    else
        ps_disc::import(contents / cue, home / "ps1-oubu", p);
}
}
