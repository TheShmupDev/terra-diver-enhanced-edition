R"HLSL(
cbuffer Geometry : register(b0) {
    int4 dims;
    int4 grid;
};
Texture2D<float4> Source : register(t0);
RWTexture2D<float4> Output : register(u0);
#define vec2 float2
#define vec3 float3
#define vec4 float4
#define mod fmod
float3 readPixel(float2 pos, float2 size) {
    return pow(Source.Load(int3(clamp(pos, 0., size-1.), 0)).rgb, 2.4);
}
)HLSL"
#include "crt_pvm_shader.inc"
R"HLSL(
[numthreads(16, 8, 1)]
void Pvm(uint3 thread : SV_DispatchThreadID) {
    if (thread.x >= uint(dims.z) || thread.y >= uint(dims.w)) return;
    Output[thread.xy] = float4(pvmColor(float2(thread.xy), float4(dims), float(grid.z)), 1.);
}
)HLSL"
