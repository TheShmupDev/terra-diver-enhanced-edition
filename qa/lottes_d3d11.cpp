// Windows CMake target terra_check_lottes_gpu: offscreen hardware comparison
// by default, or pass "warp" to use the software D3D11 device. Pass "lite"
// or "pvm" to test the respective single-dispatch mode.
#include "crt_filters.h"
#include "crt_lottes_d3d11.h"
#include <d3d11.h>
#include <algorithm>
#include <array>
#include <cstdlib>
#include <utility>
#include <cstdio>
#include <stdexcept>
#include <string_view>
#include <vector>

template<class T> struct Com {
    T* ptr{};
    Com() = default;
    Com(const Com&) = delete;
    Com(Com&& other) noexcept : ptr(std::exchange(other.ptr, nullptr)) {}
    ~Com() { if (ptr) ptr->Release(); }
    T* operator->() const { return ptr; }
};

static void check(HRESULT result, const char* what) {
    if (FAILED(result)) {
        std::fprintf(stderr, "%s failed: 0x%08lx\n", what, static_cast<unsigned long>(result));
        throw std::runtime_error(what);
    }
}
static Com<ID3D11Query> query(ID3D11Device* dev, D3D11_QUERY mode) {
    Com<ID3D11Query> ptr;
    D3D11_QUERY_DESC desc{mode, 0};
    check(dev->CreateQuery(&desc, &ptr.ptr), "CreateQuery");
    return ptr;
}
template<class T> static void fetch(ID3D11DeviceContext* ctx, ID3D11Query* q, T& result) {
    HRESULT status;
    do {
        status = ctx->GetData(q, &result, sizeof(T), 0);
        if (status == S_FALSE) Sleep(0);
    } while (status == S_FALSE);
    check(status, "GetData");
}

int main(int argc, char** argv) {
    bool warp = false, lite = false, pvm = false;
    for (int i = 1; i < argc; ++i) {
        warp |= std::string_view(argv[i]) == "warp";
        lite |= std::string_view(argv[i]) == "lite";
        pvm |= std::string_view(argv[i]) == "pvm";
    }
    Com<ID3D11Device> device;
    Com<ID3D11DeviceContext> context;
    check(D3D11CreateDevice(nullptr, warp ? D3D_DRIVER_TYPE_WARP : D3D_DRIVER_TYPE_HARDWARE, nullptr,
                           0, nullptr, 0, D3D11_SDK_VERSION, &device.ptr, nullptr, &context.ptr),
          "D3D11CreateDevice");
    std::printf("D3D11 feature level 0x%x (%s)\n", device->GetFeatureLevel(), warp ? "WARP" : "hardware");
    crt::Filter cpu;
    const auto mode = pvm ? crt::Mode::Pvm : lite ? crt::Mode::LottesLite : crt::Mode::Lottes;
    crt::LottesD3D11 gpu(device.ptr, mode);
    struct Shape { int sw, sh, w, h, offset; };
    for (auto [sw, sh, w, h, x] : {
             Shape{352, 240, 640, 480, 0}, Shape{352, 240, 959, 719, 3},
             Shape{352, 240, 1280, 960, 7}, Shape{320, 224, 1280, 960, 11},
             Shape{352, 240, 1920, 1440, 320}, Shape{352, 240, 2880, 2160, 480},
             // Real 1440p drawables: 4:3 Fit, 4:3 Integer and Square Pixels (Fit).
             Shape{352, 224, 1920, 1440, 320}, Shape{352, 224, 1792, 1344, 384},
             Shape{352, 224, 2263, 1440, 148}, Shape{352, 448, 1131, 1440, 714},
             Shape{704, 448, 2263, 1440, 148},
             Shape{16, 19, 7, 6, 5}}) {
        std::vector<uint32_t> source(sw * sh), reference(w * h);
        for (int y = 0; y < sh; ++y) {
            for (int i = 0; i < sw; ++i) {
                uint32_t noise = 0x9e3779b9u * (i + y * sw);
                noise ^= noise >> 13;
                source[y * sw + i] = y >= sh / 2 ? noise :
                    (i < sw / 3 ? 0x00ffffffu : i < sw * 2 / 3 ? uint32_t(i * 0x010101u) : 0xff0000u);
            }
        }
        auto* result = gpu.render(source.data(), sw, sh, w, h, x, 9);
        if (!result) throw std::runtime_error("Lottes GPU unavailable");
        if (gpu.render(source.data(), sw, sh, w, h, x + 12, 9) != result)
            throw std::runtime_error("Unexpected Lottes texture identity change");
        // Check reuse across a real pixel-origin change too, then restore the reference phase.
        if (gpu.render(source.data(), sw, sh, w, h, x + 1, 9) != result ||
            gpu.render(source.data(), sw, sh, w, h, x, 9) != result)
            throw std::runtime_error("Unexpected Lottes texture identity change on origin");
        // Mimic SDL using the same texture as pixel shader input on the last
        // present. Force a different next frame so stale writes cannot pass.
        Com<ID3D11ShaderResourceView> prior_frame;
        check(device->CreateShaderResourceView(result, nullptr, &prior_frame.ptr), "Create renderer SRV");
        context->PSSetShaderResources(0, 1, &prior_frame.ptr);
        for (auto& pixel : source) pixel ^= 0x00ffffffu;
        if (gpu.render(source.data(), sw, sh, w, h, x, 9) != result)
            throw std::runtime_error("Repeated Lottes render failed with prior PS binding");
        cpu.render(mode, source.data(), sw, sh, reference.data(), w, h, w, false, x, 9);
        D3D11_TEXTURE2D_DESC desc{};
        result->GetDesc(&desc);
        desc.Usage = D3D11_USAGE_STAGING;
        desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        desc.BindFlags = 0;
        Com<ID3D11Texture2D> cpu_buffer;
        check(device->CreateTexture2D(&desc, nullptr, &cpu_buffer.ptr), "Create staging texture");
        context->CopyResource(cpu_buffer.ptr, result);
        D3D11_MAPPED_SUBRESOURCE mapped{};
        check(context->Map(cpu_buffer.ptr, 0, D3D11_MAP_READ, 0, &mapped), "Read rendered texture");
        uint64_t channels_off = 0, total_delta = 0;
        int max_diff = 0;
        for (int y = 0; y < h; ++y) {
            auto* row = static_cast<const unsigned char*>(mapped.pData) + size_t(y) * mapped.RowPitch;
            for (int i = 0; i < w; ++i) {
                if (row[4 * i + 3] != 255) throw std::runtime_error("Incorrect output alpha");
                for (int c = 0; c < 3; ++c) {
                    const int expected = (reference[y * w + i] >> (16 - c * 8)) & 255;
                    const int difference = std::abs(int(row[4 * i + c]) - expected);
                    max_diff = std::max(max_diff, difference);
                    channels_off += difference != 0;
                    total_delta += difference;
                }
            }
        }
        context->Unmap(cpu_buffer.ptr, 0);
        // GPU timing queries are only in this offline test, not in playback.
        constexpr int iterations = 6;
        auto validity = query(device.ptr, D3D11_QUERY_TIMESTAMP_DISJOINT);
        auto begin = query(device.ptr, D3D11_QUERY_TIMESTAMP);
        auto end = query(device.ptr, D3D11_QUERY_TIMESTAMP);
        context->Begin(validity.ptr);
        context->End(begin.ptr);
        for (int i = 0; i < iterations; ++i) gpu.render(source.data(), sw, sh, w, h, x, 9);
        context->End(end.ptr);
        context->End(validity.ptr);
        UINT64 from{}, to{};
        D3D11_QUERY_DATA_TIMESTAMP_DISJOINT ticks{};
        fetch(context.ptr, validity.ptr, ticks);
        fetch(context.ptr, begin.ptr, from);
        fetch(context.ptr, end.ptr, to);
        std::printf("%dx%d -> %dx%d (+%d): max channel delta %d; %llu/%llu differ; %.3f ms GPU\n",
                    sw, sh, w, h, x, max_diff, static_cast<unsigned long long>(channels_off),
                    static_cast<unsigned long long>(3ull * w * h),
                    !ticks.Disjoint && ticks.Frequency ? (to - from) * 1000. / ticks.Frequency / iterations : -1.);
        // Lite uses implementation-dependent hardware sRGB decode and
        // subpixel quantization; regular retains its stricter software LUT.
        if (pvm ? max_diff > 4 || total_delta > 3ull * w * h / 4 :
            lite ? max_diff > 5 || total_delta > 3ull * w * h / 2 :
                   max_diff > 1 || channels_off > 3ull * w * h / 100) return 3;
    }
}
