R"HLSL(
cbuffer Geometry : register(b0) {
    int4 dims; // source width/height, raster width/height
    int4 grid; // unused, unused, physical x offset mod 3, unused
    uint4 offsets; // column UVs, row UVs/weights, sRGB encoder, tone controls
};
// BGRA sRGB source: texture hardware converts texels to linear before
// horizontal filtering. Each fetch stays on a single source scanline.
Texture2D<float4> Source : register(t0);
SamplerState LinearClamp : register(s0);
Buffer<uint> Table : register(t4);
RWTexture2D<float4> Output : register(u0);

[numthreads(16, 8, 1)]
void Lite(uint3 thread : SV_DispatchThreadID) {
    const uint2 p = thread.xy;
    if (p.x >= uint(dims.z) || p.y >= uint(dims.w)) return;
    const float u = asfloat(Table[offsets.x + p.x]);
    const uint row = offsets.y + p.y * 4;
    precise float3 color = Source.SampleLevel(LinearClamp, float2(u, asfloat(Table[row])), 0).rgb *
                           asfloat(Table[row + 2]) +
                           Source.SampleLevel(LinearClamp, float2(u, asfloat(Table[row + 1])), 0).rgb *
                           asfloat(Table[row + 3]);
    const uint stripe = (p.x + uint(grid.z)) % 3;
    const float dark = asfloat(Table[offsets.w + 2]);
    color *= float3(stripe == 0 ? dark : 1, stripe == 1 ? dark : 1, stripe == 2 ? dark : 1);
    const float peak = max(color.r, max(color.g, color.b));
    color *= 1 / (peak * asfloat(Table[offsets.w]) + asfloat(Table[offsets.w + 1]));
    const uint3 bin = uint3(saturate(color) * 4096 + .5);
    const uint3 coded = uint3(Table[offsets.z + bin.r], Table[offsets.z + bin.g], Table[offsets.z + bin.b]);
    Output[p] = float4(float3(coded) / 255, 1);
}
)HLSL"
