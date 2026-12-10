// Fixed CRT Royale passes, derived from crt-royale-reshade (GPL-2.0-or-later).
// See licenses/CRT-filters.txt. Geometry, coefficients and lookup tables are
// calculated from the same preset used by the original CPU renderer.
R"HLSL(
cbuffer Frame : register(b0) {
    int4 dim;
    int4 shape;
    float4 gain; // beam center, inverse center difference, amplification, contrast
    float4 blendInfo; // diffusion weight, bloom contribution, extra contribution, inverse taps
    float4 scatter[2];
    float4 bloom[6];
};
struct Column {
    int left, mid, right, sampleA, sampleB;
    float fraction, mask;
};
struct Row {
    int sampleA, sampleB;
    float fraction;
    int border;
};
Texture2D<uint> sourceTex : register(t0);
Texture2D<float4> texA : register(t1);
Texture2D<float4> texB : register(t2);
Texture2D<float4> texC : register(t3);
StructuredBuffer<Column> columns : register(t4);
StructuredBuffer<Row> rows : register(t5);
StructuredBuffer<int2> beamTaps : register(t6);
StructuredBuffer<float> beamLut : register(t7);
StructuredBuffer<uint> gammaLut : register(t8);
StructuredBuffer<float> borders : register(t9);
RWTexture2D<float4> targetA : register(u0);
RWTexture2D<float4> targetB : register(u1);

uint3 unpackRgb(uint p) { return (p >> uint3(16,8,0)) & 255; }
float3 readA(int2 q) { return texA.Load(int3(q,0)).rgb; }
float3 readB(int2 q) { return texB.Load(int3(q,0)).rgb; }
float3 readC(int2 q) { return texC.Load(int3(q,0)).rgb; }
float3 interpolate(float3 a, float3 b, float t) {
    precise float3 value = a + (b-a)*t;
    return value;
}
float3 lowA(Column c, Row r) {
    return interpolate(
        interpolate(readA(int2(c.sampleA,r.sampleA)),readA(int2(c.sampleA,r.sampleB)),r.fraction),
        interpolate(readA(int2(c.sampleB,r.sampleA)),readA(int2(c.sampleB,r.sampleB)),r.fraction),c.fraction);
}
float3 lowC(Column c, Row r) {
    return interpolate(
        interpolate(readC(int2(c.sampleA,r.sampleA)),readC(int2(c.sampleA,r.sampleB)),r.fraction),
        interpolate(readC(int2(c.sampleB,r.sampleA)),readC(int2(c.sampleB,r.sampleB)),r.fraction),c.fraction);
}
bool full(int2 xy) { return xy.x < dim.x && xy.y < dim.y; }
bool small(int2 xy) { return xy.x < dim.z && xy.y < dim.w; }

[numthreads(16,16,1)]
void Beam(uint3 id : SV_DispatchThreadID) {
    int2 xy = int2(id.xy);
    if (!full(xy)) return;
    Column c=columns[xy.x];
    precise float3 total=0;
    [loop] for (int n=0; n<shape.z; ++n) {
        int2 tap=beamTaps[xy.y*shape.z+n];
        uint3 sum=unpackRgb(sourceTex.Load(int3(c.left,tap.x,0))) +
                  unpackRgb(sourceTex.Load(int3(c.mid,tap.x,0))) +
                  unpackRgb(sourceTex.Load(int3(c.right,tap.x,0)));
        int base=tap.y*766;
        float3 value=float3(beamLut[base+sum.r],beamLut[base+sum.g],beamLut[base+sum.b]);
        total=shape.z==1 ? value : total + value*blendInfo.w;
    }
    targetA[xy]=float4(total,1);
}
float3 downTap(int col,int top) {
    col=clamp(col,0,dim.x-1);
    precise float3 value=readA(int2(col,clamp(top,0,dim.y-1)))+
                        (readA(int2(col,clamp(top+1,0,dim.y-1)))+
                         readA(int2(col,clamp(top+2,0,dim.y-1))))*2+
                         readA(int2(col,clamp(top+3,0,dim.y-1)));
    return value;
}
[numthreads(16,16,1)]
void Down(uint3 id : SV_DispatchThreadID) {
    int2 xy=int2(id.xy);
    if (!small(xy)) return;
    int2 pos=xy*4-shape.xy;
    precise float3 result=(downTap(pos.x,pos.y)+downTap(pos.x+3,pos.y)+
                         (downTap(pos.x+1,pos.y)+downTap(pos.x+2,pos.y))*2)*(1.0/36.0);
    targetA[xy]=float4(result,1);
}
[numthreads(16,16,1)]
void DiffuseV(uint3 id : SV_DispatchThreadID) {
    int2 xy=int2(id.xy);
    if (!small(xy)) return;
    precise float3 sum=readA(xy)*scatter[0][0];
    [unroll] for (int n=1;n<=4;++n)
        sum=sum+(readA(int2(xy.x,max(0,xy.y-n)))+
                 readA(int2(xy.x,min(dim.w-1,xy.y+n))))*scatter[n/4][n%4];
    targetA[xy]=float4(sum,1);
}
[numthreads(16,16,1)]
void DiffuseH(uint3 id : SV_DispatchThreadID) {
    int2 xy=int2(id.xy);
    if (!small(xy)) return;
    precise float3 sum=readA(xy)*scatter[0][0];
    [unroll] for (int n=1;n<=4;++n)
        sum=sum+(readA(int2(max(0,xy.x-n),xy.y))+
                 readA(int2(min(dim.z-1,xy.x+n),xy.y)))*scatter[n/4][n%4];
    targetA[xy]=float4(sum,1);
}
[numthreads(16,16,1)]
void Bright(uint3 id : SV_DispatchThreadID) {
    int2 xy=int2(id.xy);
    if (!full(xy)) return;
    Column c=columns[xy.x];
    precise float3 beam=readB(xy)*(c.mask*gain.z);
    precise float3 area=lowA(c,rows[xy.y])*gain.w;
    precise float3 excess=beam+max(0.0,area-beam*gain.x)-1.0;
    precise float3 spill=clamp(excess*gain.y,0.0,beam);
    precise float3 glow=blendInfo.y*beam+blendInfo.z*spill;
    targetA[xy]=float4(glow,1);
    targetB[xy]=float4(beam-glow,1);
}
[numthreads(16,16,1)]
void BloomH(uint3 id : SV_DispatchThreadID) {
    int2 xy=int2(id.xy);
    if (!full(xy)) return;
    precise float3 sum=readA(xy)*bloom[0][0];
    [loop] for (int n=1;n<=shape.w;++n)
        sum=sum+(readA(int2(max(0,xy.x-n),xy.y))+
                 readA(int2(min(dim.x-1,xy.x+n),xy.y)))*bloom[n/4][n%4];
    targetA[xy]=float4(sum,1);
}
[numthreads(16,16,1)]
void Compose(uint3 id : SV_DispatchThreadID) {
    int2 xy=int2(id.xy);
    if (!full(xy)) return;
    precise float3 sum=readA(xy)*bloom[0][0];
    [loop] for (int n=1;n<=shape.w;++n)
        sum=sum+(readA(int2(xy.x,max(0,xy.y-n)))+
                 readA(int2(xy.x,min(dim.y-1,xy.y+n))))*bloom[n/4][n%4];
    Row r=rows[xy.y];
    precise float3 rgb=interpolate(readB(xy)+sum,lowC(columns[xy.x],r)*gain.w,blendInfo.x);
    float edge=borders[r.border+xy.x];
    if (edge>=0) rgb=rgb*edge;
    uint3 at=uint3(saturate(rgb)*4096.0+0.5);
    targetA[xy]=float4(float3(gammaLut[at.r],gammaLut[at.g],gammaLut[at.b])/255.0,1);
}
)HLSL"
