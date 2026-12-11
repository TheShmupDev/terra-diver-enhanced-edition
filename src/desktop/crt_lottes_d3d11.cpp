#ifdef _WIN32
#include "crt_lottes_d3d11.h"
#include "crt_sampling.h"
#include "crt_lottes_lite.h"
#include <d3d11.h>
#include <d3dcompiler.h>
#include <bit>
#include <cstdio>
#include <cstring>

namespace crt {
namespace {
constexpr int beam_phases = 128;
constexpr auto shader =
#include "crt_lottes_shader.inc"
;
constexpr auto lite_shader =
#include "crt_lottes_lite_shader.inc"
;
template<class T> struct Com {
    T* ptr{};
    ~Com() { reset(); }
    Com() = default;
    Com(const Com&) = delete;
    Com& operator=(const Com&) = delete;
    void reset() { if (ptr) ptr->Release(); ptr = nullptr; }
    T** put() { reset(); return &ptr; }
    T* operator->() const { return ptr; }
    explicit operator bool() const { return ptr != nullptr; }
};

constexpr auto pvm_shader =
#include "crt_pvm_d3d11.inc"
;

struct Surface {
    Com<ID3D11Texture2D> texture;
    Com<ID3D11ShaderResourceView> srv;
    Com<ID3D11UnorderedAccessView> uav;
    int width{}, height{};
    DXGI_FORMAT type{};
    bool create(ID3D11Device* device, DXGI_FORMAT format, int w, int h,
                bool writable, bool upload = false) {
        if (texture && width == w && height == h && type == format) return true;
        width = height = 0;
        srv.reset(); uav.reset(); texture.reset();
        D3D11_TEXTURE2D_DESC desc{};
        desc.Width = w; desc.Height = h; desc.MipLevels = desc.ArraySize = 1;
        desc.Format = format; desc.SampleDesc.Count = 1;
        desc.Usage = upload ? D3D11_USAGE_DYNAMIC : D3D11_USAGE_DEFAULT;
        desc.BindFlags = D3D11_BIND_SHADER_RESOURCE | (writable ? D3D11_BIND_UNORDERED_ACCESS : 0);
        desc.CPUAccessFlags = upload ? D3D11_CPU_ACCESS_WRITE : 0;
        if (FAILED(device->CreateTexture2D(&desc, nullptr, texture.put())) ||
            FAILED(device->CreateShaderResourceView(texture.ptr, nullptr, srv.put())) ||
            (writable && FAILED(device->CreateUnorderedAccessView(texture.ptr, nullptr, uav.put())))) return false;
        width = w; height = h; type = format;
        return true;
    }
};

struct Geometry {
    std::array<int32_t, 4> dims{}, grid{};
    std::array<uint32_t, 4> offsets{};
};
static_assert(sizeof(Geometry) == 48);

std::vector<uint32_t> make_tables(Geometry& g) {
    const auto [sw, sh, w, h] = g.dims;
    const int origin = g.grid[2];
    double lines = double(sh) / h;
    const int beam_samples = h < 3 * sh ? 8 * int(std::ceil(lines)) : 1;
    g.grid = {sw, 256 + 8 * (lottes_phases + 1), origin, beam_samples};
    std::vector<uint32_t> data;
    auto add = [&](float v) { data.push_back(std::bit_cast<uint32_t>(v)); };
    constexpr int total = 255;
    for (int i = 0; i <= total; ++i) {
        float c = float(i) / total;
        add(c <= .04045f ? c / 12.92f : std::pow((c + .055f) / 1.055f, 2.4f));
    }
    g.offsets[0] = uint32_t(data.size());
    for (int p = 0; p <= lottes_phases; ++p) {
        const float dist = .5f - float(p) / lottes_phases;
        for (int n : {3, 5}) {
            float sum = 0, kernel[5];
            for (int i = 0; i < n; ++i) {
                const float d = dist + (i - n / 2);
                sum += kernel[i] = std::exp2(-3.f * d * d);
            }
            for (int i = 0; i < n; ++i) add(kernel[i] / sum);
        }
    }
    for (int x = 0; x < w; ++x) {
        const auto [cell, phase] = lottes_column(x, w, sw);
        data.push_back(cell);
        data.push_back(phase);
    }
    g.offsets[1] = uint32_t(data.size());
    for (int p = 0; p <= beam_phases; ++p) {
        for (int i = 0; i < 3; ++i) {
            float d = .5f - float(p) / beam_phases + i - 1;
            add(std::exp2(-8.f * d * d));
        }
    }
    g.offsets[2] = uint32_t(data.size());
    for (int i = 0; i <= levels; ++i)
        data.push_back(uint8_t(std::lround(255 * srgb(float(i) / levels))));
    g.offsets[3] = uint32_t(data.size());
    const double offset = h == 2 * sh ? -0.25 : 0;
    for (int y = 0; y < h; ++y) {
        for (int k = 0; k < beam_samples; ++k) {
            double position = (y + (k + 0.5) / beam_samples) * lines + offset;
            int line = int(std::floor(position));
            data.push_back(clip(line, sh));
            data.push_back(int(std::lround((position - line) * beam_phases)));
        }
    }
    return data;
}

std::vector<uint32_t> lite_tables(Geometry& g) {
    const auto [sw, sh, w, h] = g.dims;
    std::vector<uint32_t> data;
    auto add = [&](float v) { data.push_back(std::bit_cast<uint32_t>(v)); };
    g.offsets[0] = 0;
    for (int x = 0; x < w; ++x) {
        const auto [a, b, blend] = lite::column(x, w, sw);
        add((a + .5f + (b - a) * blend) / sw);
    }
    g.offsets[1] = uint32_t(data.size());
    for (int y = 0; y < h; ++y) {
        const auto [a, b, wa, wb] = lite::row(y, h, sh);
        add((a + .5f) / sh);
        add((b + .5f) / sh);
        add(wa);
        add(wb);
    }
    g.offsets[2] = uint32_t(data.size());
    for (int i = 0; i <= levels; ++i)
        data.push_back(uint8_t(std::lround(255 * srgb(float(i) / levels))));
    g.offsets[3] = uint32_t(data.size());
    add(lite::tone_y);
    add(lite::tone_z);
    add(lite::mask_dark);
    return data;
}
}

struct LottesD3D11::State {
    Com<ID3D11Device> device;
    Com<ID3D11DeviceContext> context;
    Com<ID3D11ComputeShader> gather, reconstruct, resolve;
    Com<ID3D11SamplerState> sampler;
    const bool lightweight, pvm;
    Com<ID3D11Buffer> geometry, table;
    Com<ID3D11ShaderResourceView> view;
    Surface source, grid, horz3, horz5, output;
    Geometry cached{};
    int output_width{}, output_height{};
    bool ready{};

    State(ID3D11Device* dev, Mode mode) : lightweight(mode == Mode::LottesLite), pvm(mode == Mode::Pvm) {
        if (!dev || dev->GetFeatureLevel() < D3D_FEATURE_LEVEL_11_0) return;
        UINT format_support = 0;
        if (FAILED(dev->CheckFormatSupport(DXGI_FORMAT_R8G8B8A8_UNORM, &format_support)) ||
            !(format_support & D3D11_FORMAT_SUPPORT_TYPED_UNORDERED_ACCESS_VIEW)) return;
        if (lightweight) {
            if (FAILED(dev->CheckFormatSupport(DXGI_FORMAT_B8G8R8A8_UNORM_SRGB, &format_support)) ||
                !(format_support & D3D11_FORMAT_SUPPORT_SHADER_SAMPLE)) return;
            D3D11_SAMPLER_DESC filter{};
            filter.Filter = D3D11_FILTER_MIN_MAG_LINEAR_MIP_POINT;
            filter.AddressU = filter.AddressV = filter.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
            filter.MaxAnisotropy = 1;
            filter.ComparisonFunc = D3D11_COMPARISON_NEVER;
            if (FAILED(dev->CreateSamplerState(&filter, sampler.put()))) return;
        }
        dev->AddRef();
        device.ptr = dev;
        dev->GetImmediateContext(context.put());
        if (!context) return;
        auto compiler = LoadLibraryExW(L"d3dcompiler_47.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
        if (!compiler) return;
        auto compile = reinterpret_cast<decltype(&D3DCompile)>(GetProcAddress(compiler, "D3DCompile"));
        auto make = [&](const char* entry, Com<ID3D11ComputeShader>& target) {
            const auto* source_text = pvm ? pvm_shader : lightweight ? lite_shader : shader;
            Com<ID3DBlob> bytecode, errors;
            if (!compile) return false;
            if (FAILED(compile(source_text, std::strlen(source_text), "Terra Diver Lottes", nullptr, nullptr, entry,
                               "cs_5_0", D3DCOMPILE_OPTIMIZATION_LEVEL3 | D3DCOMPILE_IEEE_STRICTNESS,
                               0, bytecode.put(), errors.put()))) {
                if (errors) std::fprintf(stderr, "Lottes D3D11 %s: %.*s\n", entry,
                    int(errors->GetBufferSize()), static_cast<const char*>(errors->GetBufferPointer()));
                return false;
            }
            return SUCCEEDED(dev->CreateComputeShader(bytecode->GetBufferPointer(), bytecode->GetBufferSize(),
                                                       nullptr, target.put()));
        };
        const bool compiled = pvm ? make("Pvm", resolve) : lightweight ? make("Lite", resolve) :
                              make("Gather", gather) && make("Reconstruct", reconstruct) && make("Resolve", resolve);
        FreeLibrary(compiler);
        D3D11_BUFFER_DESC desc{};
        desc.ByteWidth = sizeof(Geometry); desc.Usage = D3D11_USAGE_DEFAULT;
        desc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
        ready = compiled && SUCCEEDED(dev->CreateBuffer(&desc, nullptr, geometry.put()));
    }

    bool configure(Geometry dims) {
        if (!pvm) {
            const auto data = lightweight ? lite_tables(dims) : make_tables(dims);
            if (!upload_tables(data)) return false;
        }
        const auto [sw, sh, w, h] = dims.dims;
        const int groups = dims.grid[0];
        if (groups + 4 > D3D11_REQ_TEXTURE2D_U_OR_V_DIMENSION) return false;
        auto* d = device.ptr;
        if (output_width != w || output_height != h || !output.texture) {
            output_width = output_height = 0;
            if (!output.create(d, DXGI_FORMAT_R8G8B8A8_UNORM, w, h, true)) return false;
            output_width = w; output_height = h;
        }
        if (pvm) {
            if (!source.create(d, DXGI_FORMAT_B8G8R8A8_UNORM, sw, sh, false, true)) return false;
        } else if (lightweight) {
            if (!source.create(d, DXGI_FORMAT_B8G8R8A8_UNORM_SRGB, sw, sh, false, true)) return false;
        } else {
            if (!source.create(d, DXGI_FORMAT_R32_UINT, sw, sh, false, true) ||
                !grid.create(d, DXGI_FORMAT_R32G32B32A32_FLOAT, groups + 4, sh, true) ||
                !horz3.create(d, DXGI_FORMAT_R32G32B32A32_FLOAT, w, sh, true) ||
                !horz5.create(d, DXGI_FORMAT_R32G32B32A32_FLOAT, w, sh, true)) return false;
        }
        context->UpdateSubresource(geometry.ptr, 0, nullptr, &dims, 0, 0);
        cached = dims;
        return true;
    }

    bool upload_tables(const std::vector<uint32_t>& data) {
        auto* d = device.ptr;
        D3D11_BUFFER_DESC desc{};
        desc.ByteWidth = UINT(data.size() * sizeof(uint32_t));
        desc.Usage = D3D11_USAGE_IMMUTABLE; desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        D3D11_SUBRESOURCE_DATA initial{data.data(), 0, 0};
        view.reset();
        if (FAILED(d->CreateBuffer(&desc, &initial, table.put()))) return false;
        D3D11_SHADER_RESOURCE_VIEW_DESC vd{};
        vd.Format = DXGI_FORMAT_R32_UINT; vd.ViewDimension = D3D11_SRV_DIMENSION_BUFFER;
        vd.Buffer.NumElements = UINT(data.size());
        if (FAILED(d->CreateShaderResourceView(table.ptr, &vd, view.put()))) return false;
        return true;
    }

    ID3D11Texture2D* render(const uint32_t* pixels, int sw, int sh, int w, int h, int x) {
        constexpr int limit = D3D11_REQ_TEXTURE2D_U_OR_V_DIMENSION;
        if (!ready || !pixels || sw < 1 || sh < 1 || w < 1 || h < 1 || x < 0 ||
            sw > limit || sh > limit || w > limit || h > limit) return nullptr;
        x %= 3; // Grille repeats every three physical output pixels.
        const std::array<int32_t, 4> dims{sw, sh, w, h};
        if (cached.dims != dims || cached.grid[2] != x) {
            // Keep valid cached geometry only after complete (re)allocation.
            cached = {};
            Geometry next{};
            next.dims = dims; next.grid[2] = x;
            if (!configure(next)) return nullptr;
        }
        D3D11_MAPPED_SUBRESOURCE mapped{};
        if (FAILED(context->Map(source.texture.ptr, 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) return nullptr;
        for (int y = 0; y < sh; ++y)
            std::memcpy(static_cast<unsigned char*>(mapped.pData) + size_t(y) * mapped.RowPitch,
                        pixels + size_t(y) * sw, size_t(sw) * sizeof(uint32_t));
        context->Unmap(source.texture.ptr, 0);
        auto dispatch = [&](ID3D11ComputeShader* cs, int width, int height,
                            const std::array<ID3D11ShaderResourceView*, 5>& inputs,
                            ID3D11UnorderedAccessView* out, ID3D11UnorderedAccessView* second = nullptr) {
            ID3D11UnorderedAccessView* targets[]{out, second};
            context->CSSetShader(cs, nullptr, 0);
            context->CSSetShaderResources(0, UINT(inputs.size()), inputs.data());
            context->CSSetUnorderedAccessViews(0, 2, targets, nullptr);
            context->Dispatch(UINT(width + 15) / 16, UINT(height + 7) / 8, 1);
            // Release producer UAVs and input SRVs before feeding the next pass.
            ID3D11ShaderResourceView* no_inputs[5]{};
            ID3D11UnorderedAccessView* no_targets[2]{};
            context->CSSetUnorderedAccessViews(0, 2, no_targets, nullptr);
            context->CSSetShaderResources(0, 5, no_inputs);
        };
        context->CSSetConstantBuffers(0, 1, &geometry.ptr);
        if (pvm) {
            dispatch(resolve.ptr, w, h, {source.srv.ptr}, output.uav.ptr);
        } else if (lightweight) {
            context->CSSetSamplers(0, 1, &sampler.ptr);
            dispatch(resolve.ptr, w, h, {source.srv.ptr, nullptr, nullptr, nullptr, view.ptr}, output.uav.ptr);
            ID3D11SamplerState* no_sampler = nullptr;
            context->CSSetSamplers(0, 1, &no_sampler);
        } else {
            dispatch(gather.ptr, cached.grid[0] + 4, sh, {source.srv.ptr, nullptr, nullptr, nullptr, view.ptr}, grid.uav.ptr);
            dispatch(reconstruct.ptr, w, sh, {nullptr, grid.srv.ptr, nullptr, nullptr, view.ptr}, horz3.uav.ptr, horz5.uav.ptr);
            dispatch(resolve.ptr, w, h, {nullptr, nullptr, horz3.srv.ptr, horz5.srv.ptr, view.ptr}, output.uav.ptr);
        }
        ID3D11Buffer* none = nullptr;
        context->CSSetConstantBuffers(0, 1, &none);
        context->CSSetShader(nullptr, nullptr, 0);
        if (FAILED(device->GetDeviceRemovedReason())) return nullptr;
        return output.texture.ptr;
    }
};

LottesD3D11::LottesD3D11(ID3D11Device* device, Mode mode) : state(std::make_unique<State>(device, mode)) {}
LottesD3D11::~LottesD3D11() = default;
ID3D11Texture2D* LottesD3D11::render(const uint32_t* source, int sw, int sh, int w, int h, int x, int /*y*/) {
    return state->render(source, sw, sh, w, h, x);
}
}
#endif
