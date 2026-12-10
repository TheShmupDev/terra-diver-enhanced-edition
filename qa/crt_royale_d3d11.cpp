// Standalone offscreen hardware parity/throughput test for all CRT Royale
// passes. Link with crt_royale_d3d11.cpp and the CPU CRT sources; no SDL needed.
#include "crt_royale_d3d11.h"
#include "crt_filters.h"
#include <windows.h>
#include <d3d11.h>
#include <dxgi.h>
#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <stdexcept>
#include <vector>

template<class T> struct Ref {
    T* p=nullptr;
    ~Ref(){ if (p) p->Release(); }
    T* operator->() const { return p; }
    T** put(){ return &p; }
};
static void checked(HRESULT hr, const char* what) {
    if (FAILED(hr)) {
        std::fprintf(stderr,"%s failed: 0x%08lx\n",what,(unsigned long)hr);
        throw std::runtime_error(what);
    }
}

template<class T>
static T result(ID3D11DeviceContext* ctx,ID3D11Query* q) {
    T value{};
    for (int i=0;i<10000;++i) {
        const auto hr=ctx->GetData(q,&value,sizeof(value),0);
        if (hr==S_OK) return value;
        checked(hr,"GPU query");
        Sleep(1);
    }
    throw std::runtime_error("GPU query timed out");
}

int main() {
    try {
        Ref<ID3D11Device> dev;
        Ref<ID3D11DeviceContext> ctx;
        D3D_FEATURE_LEVEL level;
        checked(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_HARDWARE,nullptr,0,nullptr,0,D3D11_SDK_VERSION,
                                  dev.put(),&level,ctx.put()),"Hardware D3D11 device");
        Ref<IDXGIDevice> dxgi;
        Ref<IDXGIAdapter> adapter;
        DXGI_ADAPTER_DESC desc{};
        checked(dev->QueryInterface(__uuidof(IDXGIDevice),reinterpret_cast<void**>(dxgi.put())),"Query IDXGIDevice");
        checked(dxgi->GetAdapter(adapter.put()),"GetAdapter");
        checked(adapter->GetDesc(&desc),"GetDesc");
        std::printf("Hardware device %ls, feature level 0x%x\n",desc.Description,unsigned(level));
        crt::Filter cpu;
        crt::D3D11Royale gpu(dev.p);
        constexpr int frames=8;
        bool good=true;
        for (const auto [sw,sh,w,h,ox,oy]:std::array<std::array<int,6>,6>{
                {{352,224,352,224,0,0},{352,224,713,535,5,7},{352,448,1001,751,21,13},
                 {352,224,1920,1440,320,0},{352,224,2880,2160,480,0},{352,224,1920,1440,319,1}}}) {
            std::vector<uint32_t> source(size_t(sw)*sh), expectation(size_t(w)*h);
            uint32_t rng=0x12345678;
            for (int y=0;y<sh;++y) for (int x=0;x<sw;++x) {
                rng=rng*1664525u+1013904223u;
                source[size_t(y)*sw+x]= y<16 || x<12 ? (rng>>5)&0xffffff :
                    (uint32_t((x*31+y*7)&255)<<16) | (uint32_t((x*11-y*13)&255)<<8) |
                     uint32_t(((x^y)*23)&255);
            }
            auto* out=gpu.render(source.data(),sw,sh,w,h,ox,oy);
            if (!out) throw std::runtime_error("Royale renderer returned no output");
            D3D11_TEXTURE2D_DESC stage_desc{};
            out->GetDesc(&stage_desc);
            if (stage_desc.Format!=DXGI_FORMAT_R8G8B8A8_UNORM || int(stage_desc.Width)!=w || int(stage_desc.Height)!=h)
                throw std::runtime_error("Output format or size changed");
            stage_desc.Usage=D3D11_USAGE_STAGING;
            stage_desc.BindFlags=0;
            stage_desc.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
            Ref<ID3D11Texture2D> staging;
            checked(dev->CreateTexture2D(&stage_desc,nullptr,staging.put()),"Readback texture");
            ctx->CopyResource(staging.p,out);
            D3D11_MAPPED_SUBRESOURCE map{};
            checked(ctx->Map(staging.p,0,D3D11_MAP_READ,0,&map),"Map readback");

            cpu.render(crt::Mode::Royale,source.data(),sw,sh,expectation.data(),w,h,w,false,ox,oy);
            uint64_t errors=0, differ=0, gt1=0, alpha=0;
            int peak=0;
            for(int y=0;y<h;++y) {
                const auto* row=static_cast<uint8_t*>(map.pData)+size_t(y)*map.RowPitch;
                for(int x=0;x<w;++x) {
                    uint32_t rgb=expectation[size_t(y)*w+x];
                    int worst=0;
                    for(int c=0;c<3;++c) {
                        int e=std::abs(int(row[4*x+c])-int((rgb>>(16-8*c))&255));
                        errors+=e; worst=std::max(worst,e);
                    }
                    differ+=worst>0; gt1+=worst>1; peak=std::max(peak,worst);
                    alpha+=row[4*x+3]!=255;
                }
            }
            ctx->Unmap(staging.p,0);
            const double mean=double(errors)/(3.*w*h);
            std::printf("%dx%d (%d,%d) from %dx%d: %llu differing pixels/%d; %llu >1; mean %.6f, max %d, wrong alpha %llu\n",
                        w,h,ox,oy,sw,sh,(unsigned long long)differ,w*h,(unsigned long long)gt1,
                        mean,peak,(unsigned long long)alpha);
            good &= peak<=1 && mean<=0.005 && alpha==0;

            Ref<ID3D11Query> disjoint, start, stop;
            D3D11_QUERY_DESC q{D3D11_QUERY_TIMESTAMP_DISJOINT,0};
            checked(dev->CreateQuery(&q,disjoint.put()),"disjoint query");
            q.Query=D3D11_QUERY_TIMESTAMP;
            checked(dev->CreateQuery(&q,start.put()),"timestamp start");
            checked(dev->CreateQuery(&q,stop.put()),"timestamp end");
            using Clock=std::chrono::steady_clock;
            const auto cpu_begin=Clock::now();
            for(int f=0;f<3;++f) {
                source[size_t(sw)*7+16]^=0x125;
                cpu.render(crt::Mode::Royale,source.data(),sw,sh,expectation.data(),w,h,w,false,ox,oy);
            }
            const double cpu_ms=std::chrono::duration<double,std::milli>(Clock::now()-cpu_begin).count()/3;
            ctx->Begin(disjoint.p); ctx->End(start.p);
            const auto submit=Clock::now();
            for(int f=0;f<frames;++f) {
                source[size_t(sw)*7+16]^=0x125;
                if(gpu.render(source.data(),sw,sh,w,h,ox,oy)!=out)
                    throw std::runtime_error("Borrowed output changed without a resize");
            }
            const double submit_ms=std::chrono::duration<double,std::milli>(Clock::now()-submit).count()/frames;
            ctx->End(stop.p); ctx->End(disjoint.p);
            auto clock=result<D3D11_QUERY_DATA_TIMESTAMP_DISJOINT>(ctx.p,disjoint.p);
            if (clock.Disjoint || !clock.Frequency) throw std::runtime_error("Invalid GPU timestamp clock");
            const auto from=result<uint64_t>(ctx.p,start.p), to=result<uint64_t>(ctx.p,stop.p);
            std::printf("  CPU %.3f ms/frame, GPU %.3f ms/frame, CPU submission %.3f ms/frame; %d GPU frames\n",
                        cpu_ms,(to-from)*1000.0/(frames*clock.Frequency),submit_ms,frames);
        }
        return good?0:1;
    } catch(const std::exception& e) {
        std::fprintf(stderr,"%s\n",e.what());
        return 2;
    }
}
