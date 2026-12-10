// Standalone exact-reference check for the vectorizable horizontal CRT blur.
#include "crt_sampling.h"
#include <array>
#include <cstdio>

int main() {
    const crt::Kernel kernel(1.75f, 21);
    // Include both overlapping/tiny edges and the contiguous path used by Fit.
    for (const int width : {1, 2, 3, 7, 11, 83, 224, 713, 1920, 2880}) {
        std::vector<crt::RGB> src(width), actual(width), reference(width);
        unsigned seed = 0x4379a8e1;
        for (auto& color : src) {
            auto next = [&] {
                seed = 1664525u * seed + 1013904223u;
                return float(seed >> 8) / 16777216.f;
            };
            color = {next(), next(), next()};
        }
        kernel.horizontal(src.data(), actual.data(), width);
        for (int x = 0; x < width; ++x)
            reference[x] = src[x] * kernel.weights[0];
        for (int tap = 1; tap < int(kernel.weights.size()); ++tap)
            for (int x = 0; x < width; ++x)
                reference[x] = reference[x] +
                    (src[crt::clip(x - tap, width)] + src[crt::clip(x + tap, width)]) * kernel.weights[tap];
        for (int x = 0; x < width; ++x) {
            const auto a = actual[x], b = reference[x];
            if (a.r != b.r || a.g != b.g || a.b != b.b) {
                std::fprintf(stderr, "CRT blur changed at column %d of %d\n", x, width);
                return 1;
            }
        }
    }
    return 0;
}
