// Test the native compositor with the completed 16-bit progressive sprite plane
// from an original-disc replay. The input arrays use Saturn bus byte order.
#include "video.h"
#include <algorithm>
#include <chrono>
#include <cstdarg>
#include <string_view>
#include <cstdlib>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

// A stock snapshot has no active optional pilots or guest UI scene.
uint8_t g_wram_h[0x100000]{};
static uint8_t sprite_plane[512 * 256 * 2];

uint32_t vdp1_reg_read(uint32_t, int) { return 0; }

#ifdef TERRA_QA_STV
// A video-memory snapshot contains a single colour RAM image.
const uint8_t* stv_palette_at_line(int) { return g_vdp2_cram; }
#endif

#ifdef TERRA_QA_SCANOUT
void vdp2_compose_lines(Frame&, int first_line, int end_line, bool display_enabled);
void vdp2_compose(Frame& frame) { vdp2_compose_lines(frame, 0, vdp2_lines(), (g_vdp2_regs[0] & 0x80) != 0); }
#endif

uint16_t vdp1_dot(int x, int y, bool double_density) {
    if (double_density || unsigned(x) >= 512 || unsigned(y) >= 256) return 0;
    const auto offset = 2 * (y * 512 + x);
    return uint16_t(sprite_plane[offset] << 8 | sprite_plane[offset + 1]);
}

void sat_note(const char* format, ...) {
    va_list args;
    va_start(args, format);
    std::vfprintf(stderr, format, args);
    va_end(args);
    std::fputc('\n', stderr);
}

[[noreturn]] void state_fail(const char* message) {
    sat_note("%s", message);
    std::exit(2);
}

int main(int argc, char** argv) {
#ifdef _WIN32
    _setmode(_fileno(stdin), _O_BINARY);
    _setmode(_fileno(stdout), _O_BINARY);
#endif
    auto read = [](auto& bytes) { return std::fread(bytes, 1, sizeof bytes, stdin) == sizeof bytes; };
    if (!read(sprite_plane) || !read(g_vdp2_vram) || !read(g_vdp2_cram) || !read(g_vdp2_regs)) return 2;
    Frame frame;
    vdp2_compose(frame);
    if (argc == 2 && std::string_view(argv[1]) == "--benchmark") {
        using Clock = std::chrono::steady_clock;
        std::vector<double> micros;
        for (int i = 0; i < 140; ++i) {
            const auto start = Clock::now();
            vdp2_compose(frame);
            if (i >= 20)
                micros.push_back(std::chrono::duration<double, std::micro>(Clock::now() - start).count());
        }
        std::sort(micros.begin(), micros.end());
        std::fprintf(stderr, "Composition over %zu samples: median %.2f us, p95 %.2f us\n",
                     micros.size(), (micros[59] + micros[60]) / 2, micros[113]);
    }
    std::printf("P6\n%d %d\n255\n", frame.w, frame.h);
    std::vector<uint8_t> rgb;
    rgb.reserve(frame.px.size() * 3);
    for (auto color : frame.px) {
        rgb.push_back(uint8_t(color >> 16));
        rgb.push_back(uint8_t(color >> 8));
        rgb.push_back(uint8_t(color));
    }
    return std::fwrite(rgb.data(), 1, rgb.size(), stdout) == rgb.size() ? 0 : 2;
}
