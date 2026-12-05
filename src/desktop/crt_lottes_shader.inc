R"HLSL(
cbuffer Geometry : register(b0) {
    int4 dims; // source width/height, raster width/height
    int4 grid; // logical groups, step, origin x, beam taps per pixel
    uint4 offsets; // horizontal weights, scan weights, sRGB encode, per-row beam taps
};
Texture2D<uint> Source : register(t0);
Texture2D<float4> Grid : register(t1);
Texture2D<float4> Horz3 : register(t2);
Texture2D<float4> Horz5 : register(t3);
Buffer<uint> Table : register(t4);
RWTexture2D<float4> Out0 : register(u0);
RWTexture2D<float4> Out1 : register(u1);
float coeff(uint at) { return asfloat(Table[at]); }

[numthreads(16, 8, 1)]
void Gather(uint3 thread : SV_DispatchThreadID) {
    int2 pos = int2(thread.xy);
    if (pos.x >= grid.x + 4 || pos.y >= dims.y) return;
    uint3 sum = 0;
    if (pos.x >= 2 && pos.x < grid.x + 2) {
        int base = (pos.x - 2) * 2;
        [unroll] for (int i = 0; i < 2; ++i) {
            int sx = asint(Table[base + i]);
            if (sx >= 0) {
                uint pixel = Source.Load(int3(sx, pos.y, 0));
                sum += uint3(pixel >> 16, pixel >> 8, pixel) & 255u;
            }
        }
    }
    uint linearOffset = grid.x * 2;
    Out0[pos] = float4(coeff(linearOffset + sum.r), coeff(linearOffset + sum.g), coeff(linearOffset + sum.b), 0);
}

[numthreads(16, 8, 1)]
void Reconstruct(uint3 thread : SV_DispatchThreadID) {
    int2 pos = int2(thread.xy);
    if (pos.x >= dims.z || pos.y >= dims.y) return;
    int gx = grid.y == 4 ? ((pos.x + (grid.z & 3)) >> 2) + 2 : pos.x + 2;
    uint kernel = offsets.x + ((pos.x + grid.z) & 3) * 8;
    precise float3 nearRow = 0, midRow = 0;
    [unroll] for (int i = 0; i < 3; ++i)
        nearRow += Grid.Load(int3(gx + i - 1, pos.y, 0)).rgb * coeff(kernel + i);
    [unroll] for (int j = 0; j < 5; ++j)
        midRow += Grid.Load(int3(gx + j - 2, pos.y, 0)).rgb * coeff(kernel + 3 + j);
    Out0[pos] = float4(nearRow, 0);
    Out1[pos] = float4(midRow, 0);
}

[numthreads(16, 8, 1)]
void Resolve(uint3 thread : SV_DispatchThreadID) {
    int2 pos = int2(thread.xy);
    if (pos.x >= dims.z || pos.y >= dims.w) return;
    precise float3 color = 0;
    uint row = offsets.w + pos.y * grid.w * 2;
    [loop] for (int k = 0; k < grid.w; ++k) {
        int scanRow = Table[row + k * 2];
        uint beam = offsets.y + Table[row + k * 2 + 1] * 3;
        // Loads outside the texture return black, just like the CPU's padded rows.
        color = color + Horz3.Load(int3(pos.x, scanRow - 1, 0)).rgb * coeff(beam) +
                Horz5.Load(int3(pos.x, scanRow, 0)).rgb * coeff(beam + 1) +
                Horz3.Load(int3(pos.x, scanRow + 1, 0)).rgb * coeff(beam + 2);
    }
    uint stripe = (uint(pos.x) + uint(grid.z)) % 3u;
    precise float3 mask = float3(stripe == 0 ? 1.5 : 0.5,
                                stripe == 1 ? 1.5 : 0.5,
                                stripe == 2 ? 1.5 : 0.5) * (2.0 / grid.w);
    uint3 bin = uint3(saturate(color * mask) * 4096 + 0.5);
    uint3 coded = uint3(Table[offsets.z + bin.r], Table[offsets.z + bin.g], Table[offsets.z + bin.b]);
    Out0[pos] = float4(float3(coded) / 255.0, 1);
}
)HLSL"
