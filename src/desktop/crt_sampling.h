#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace crt {
// Map an output pixel centre onto its game-native cell and fractional phase.
constexpr int lottes_phases = 128;
struct LottesColumn { int cell, phase; };
inline LottesColumn lottes_column(int x, int output_width, int source_width) {
    const double pos = (x + 0.5) * source_width / output_width;
    const int cell = int(pos);
    return {cell, int(std::lround((pos - cell) * lottes_phases))};
}

struct RGB {
    float r, g, b;
    RGB operator+(RGB o) const { return {r + o.r, g + o.g, b + o.b}; }
    RGB operator-(RGB o) const { return {r - o.r, g - o.g, b - o.b}; }
    RGB operator*(float s) const { return {r * s, g * s, b * s}; }
    RGB operator*(RGB o) const { return {r * o.r, g * o.g, b * o.b}; }
};
inline RGB mix(RGB a, RGB b, float k) { return a + (b - a) * k; }
inline float unit(float v) { return std::clamp(v, 0.f, 1.f); }
inline int clip(int x, int n) { return std::clamp(x, 0, n - 1); }
inline float triangle(float x) { return std::abs(1 - 2 * (x - std::floor(x))); }

struct Sample {
    int a, b;
    float fraction;
};
inline Sample sample(float coord, int size) {
    int a = int(std::floor(coord));
    return {clip(a, size), clip(a + 1, size), coord - a};
}
struct Image {
    std::vector<RGB> pixels;
    int width = 0, height = 0;
    void resize(int new_width, int new_height) {
        width = new_width;
        height = new_height;
        pixels.resize(size_t(width) * height);
    }
    RGB* row(int y) { return pixels.data() + size_t(y) * width; }
    const RGB* row(int y) const { return pixels.data() + size_t(y) * width; }
    void interpolate_row(Sample y, RGB* result) const {
        auto* a = row(y.a);
        auto* b = row(y.b);
        for (int x = 0; x < width; ++x)
            result[x] = mix(a[x], b[x], y.fraction);
    }
};
struct Kernel {
    std::vector<float> weights;
    Kernel() = default;
    Kernel(float sigma, int radius) {
        float sum = 0;
        for (int i = 0; i <= radius; ++i) {
            float v = std::exp(-0.5f * i * i / (sigma * sigma));
            if (v < 1.f / 65535)
                break;
            weights.push_back(v);
            sum += i == 0 ? v : 2 * v;
        }
        for (auto& v : weights)
            v /= sum;
    }
    void horizontal(const RGB* in, RGB* out, int width) const {
        for (int x = 0; x < width; ++x)
            out[x] = in[x] * weights[0];
        for (int i = 1; i < int(weights.size()); ++i) {
            const float weight = weights[i];
            if (i * 2 >= width) {
                for (int x = 0; x < width; ++x)
                    out[x] = out[x] + (in[clip(x - i, width)] + in[clip(x + i, width)]) * weight;
                continue;
            }
            for (int x = 0; x < i; ++x)
                out[x] = out[x] + (in[0] + in[x + i]) * weight;
            // Only the edges need clamping. The middle is a straight,
            // contiguous pair of reads, allowing the compiler to vectorize it.
            for (int x = i; x < width - i; ++x)
                out[x] = out[x] + (in[x - i] + in[x + i]) * weight;
            for (int x = width - i; x < width; ++x)
                out[x] = out[x] + (in[x - i] + in[width - 1]) * weight;
        }
    }
};
constexpr int levels = 4096;
using Encoder = std::array<uint8_t, levels + 1>;
inline uint32_t pack(RGB v, const Encoder& lut) {
    auto channel = [&](float c) { return uint32_t(lut[int(unit(c) * levels + 0.5f)]); };
    return (channel(v.r) << 16) | (channel(v.g) << 8) | channel(v.b);
}
inline RGB unpack(uint32_t c) { return {float((c >> 16) & 255), float((c >> 8) & 255), float(c & 255)}; }
inline float srgb(float x) { return x < 0.0031308f ? 12.92f * x : 1.055f * std::pow(x, 1 / 2.4f) - 0.055f; }
inline float rec709(float x) { return x < 0.018f ? 4.5f * x : 1.099f * std::pow(x, 0.45f) - 0.099f; }
} // namespace crt
