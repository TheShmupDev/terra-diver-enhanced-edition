// Fixed CRT Royale backend derived from crt-royale-reshade (GPL-2.0-or-later).
// See licenses/CRT-filters.txt. This backend runs the same stages as the CPU
// reference, on the renderer's external device and without a swapchain.
#include "crt_royale_d3d11.h"
#include "crt_sampling.h"
#include "quake_royale.h"

#include <windows.h>
#include <d3d11.h>
#include <d3dcompiler.h>

#include <array>
#include <cstdio>
#include <utility>

namespace crt {
namespace {
constexpr char shader_source[] =
#include "crt_royale_d3d11_hlsl.inc"
;
enum Pass { Beam, Down, DiffuseV, DiffuseH, Bright, BloomH, Compose, Passes };
constexpr const char* entries[] = {"Beam","Down","DiffuseV","DiffuseH","Bright","BloomH","Compose"};
constexpr int phases = 128;
constexpr int levels_3tap = 3*255;
constexpr float triad = 2560.f / quake::mask_num_triads_across;
constexpr float amplify = (255.f/53)*2*quake::levels_contrast;
static_assert(quake::beam_shape_mode == 2 && quake::scanline_thickness == 4 && quake::mask_type == 3 &&
              quake::mask_size_param == 1 && quake::enable_interlacing == 0 && quake::geom_mode_runtime == 0 &&
              quake::rec709_decode_enabled && quake::rec709_encode_enabled &&
              quake::preblur_sampling_radius[0] == 1 && quake::preblur_sampling_radius[1] == 0);

template<class T>
struct Ref {
    T* p = nullptr;
    ~Ref() { reset(); }
    Ref() = default;
    Ref(const Ref&) = delete;
    Ref& operator=(const Ref&) = delete;
    void reset(T* value = nullptr) {
        if (p) p->Release();
        p = value;
    }
    T** put() { reset(); return &p; }
    T* operator->() const { return p; }
};
struct Texture {
    Ref<ID3D11Texture2D> texture;
    Ref<ID3D11ShaderResourceView> srv;
    Ref<ID3D11UnorderedAccessView> uav;
    bool create(ID3D11Device* device,int w,int h,DXGI_FORMAT fmt,bool writable) {
        D3D11_TEXTURE2D_DESC d{};
        d.Width=w; d.Height=h; d.MipLevels=1; d.ArraySize=1;
        d.SampleDesc.Count=1; d.Format=fmt;
        d.Usage=D3D11_USAGE_DEFAULT;
        d.BindFlags=D3D11_BIND_SHADER_RESOURCE | (writable ? D3D11_BIND_UNORDERED_ACCESS : 0);
        if (FAILED(device->CreateTexture2D(&d,nullptr,texture.put())) ||
            FAILED(device->CreateShaderResourceView(texture.p,nullptr,srv.put()))) return false;
        if (!writable) { uav.reset(); return true; }
        return SUCCEEDED(device->CreateUnorderedAccessView(texture.p,nullptr,uav.put()));
    }
};
struct Table {
    Ref<ID3D11Buffer> buffer;
    Ref<ID3D11ShaderResourceView> srv;
    template<class T>
    bool create(ID3D11Device* device,const T* data,size_t count) {
        D3D11_BUFFER_DESC d{};
        d.ByteWidth=UINT(sizeof(T)*count);
        d.StructureByteStride=sizeof(T);
        d.Usage=D3D11_USAGE_IMMUTABLE;
        d.BindFlags=D3D11_BIND_SHADER_RESOURCE;
        d.MiscFlags=D3D11_RESOURCE_MISC_BUFFER_STRUCTURED;
        D3D11_SUBRESOURCE_DATA init{};
        init.pSysMem=data;
        if (FAILED(device->CreateBuffer(&d,&init,buffer.put()))) return false;
        D3D11_SHADER_RESOURCE_VIEW_DESC view{};
        view.Format=DXGI_FORMAT_UNKNOWN;
        view.ViewDimension=D3D11_SRV_DIMENSION_BUFFER;
        view.Buffer.NumElements=UINT(count);
        return SUCCEEDED(device->CreateShaderResourceView(buffer.p,&view,srv.put()));
    }
};
struct Column {
    int left, mid, right, sample_a, sample_b;
    float fraction, mask;
};
struct Row {
    int sample_a, sample_b;
    float fraction;
    int border;
};
static_assert(sizeof(Column)==28 && sizeof(Row)==16);
struct Frame {
    int dim[4], shape[4];
    float gain[4], mix[4];
    float scatter[8]{}, bloom[24]{};
};
static_assert(sizeof(Frame)==192 && sizeof(Frame)%16==0);

const auto& beam_lookup() {
    static const auto lookup=[] {
        std::array<float,(phases/2+1)*(levels_3tap+1)> out{};
        for (int phase=0;phase<=phases/2;++phase) {
            std::array<float,1024> distribution{};
            for (int i=1;i<1024;++i) {
                double c=(i-0.5)/1024;
                double alpha=std::sqrt(2.)*(quake::gaussian_beam_min_sigma+
                    (quake::gaussian_beam_max_sigma-quake::gaussian_beam_min_sigma)*std::pow(c,quake::gaussian_beam_spot_power));
                double beta=quake::gaussian_beam_min_shape+
                    (quake::gaussian_beam_max_shape-quake::gaussian_beam_min_shape)*std::pow(c,quake::gaussian_beam_shape_power);
                double gamma_arg=1/beta;
                double gamma=std::pow((gamma_arg+0.5+1.12906830989)/std::exp(1.),gamma_arg+0.5)*
                    (0.81091193096+0.48083546051/(gamma_arg+1))*beta;
                double dist=2.0*phase/phases;
                float beam=float(c*beta/(2*alpha*gamma)*std::exp(-std::pow(dist/alpha,beta)));
                distribution[i]=std::round(unit(beam)*1023)/1023;
            }
            for (int i=0;i<=levels_3tap;++i) {
                float c=i/(3*255.f);
                c=c<0.081f ? c/4.5f : std::pow((c+0.099f)/1.099f,1/0.45f);
                auto s=sample(c*1024-0.5f,1024);
                out[phase*(levels_3tap+1)+i]=distribution[s.a]+s.fraction*(distribution[s.b]-distribution[s.a]);
            }
        }
        return out;
    }();
    return lookup;
}

const auto& gamma_lookup() {
    static const auto lookup=[] {
        std::array<uint32_t,levels+1> out{};
        for (int i=0;i<=levels;++i) out[i]=uint32_t(std::lround(255*rec709(float(i)/levels)));
        return out;
    }();
    return lookup;
}
} // namespace

struct D3D11Royale::State {
    Ref<ID3D11Device> device;
    Ref<ID3D11DeviceContext> context;
    std::array<Ref<ID3D11ComputeShader>,Passes> shaders;
    Texture source, beam_or_horizontal, bright, residual, down, diffuse_v, diffuse, result;
    Table columns, rows, taps, beam, gamma, borders;
    Ref<ID3D11Buffer> constants;
    std::array<int,6> geometry{};
    int low_w=0, low_h=0;
    bool initialized=false, init_attempted=false;

    explicit State(ID3D11Device* existing) {
        if (!existing) return;
        existing->AddRef();
        device.reset(existing);
        device->GetImmediateContext(context.put());
    }

    bool initialize() {
        if (init_attempted) return initialized;
        init_attempted=true;
        if (!device.p || !context.p || device->GetFeatureLevel()<D3D_FEATURE_LEVEL_11_0) return false;
        HMODULE compiler=LoadLibraryExW(L"d3dcompiler_47.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
        if (!compiler) return false;
        const auto compile=reinterpret_cast<decltype(&D3DCompile)>(GetProcAddress(compiler,"D3DCompile"));
        const bool shaders_ok=compile && [&] {
            for (unsigned i=0;i<Passes;++i) {
                Ref<ID3DBlob> bytecode, messages;
                auto hr=compile(shader_source,sizeof(shader_source)-1,"Terra Diver CRT Royale",nullptr,nullptr,
                                entries[i],"cs_5_0",D3DCOMPILE_IEEE_STRICTNESS|D3DCOMPILE_OPTIMIZATION_LEVEL3,
                                0,bytecode.put(),messages.put());
                if (FAILED(hr)) {
                    if (messages.p) std::fprintf(stderr,"CRT Royale GPU %s: %.*s\n",entries[i],
                        int(messages->GetBufferSize()),static_cast<const char*>(messages->GetBufferPointer()));
                    return false;
                }
                if (FAILED(device->CreateComputeShader(bytecode->GetBufferPointer(),bytecode->GetBufferSize(),
                                                        nullptr,shaders[i].put()))) return false;
            }
            return true;
        }();
        FreeLibrary(compiler);
        if (!shaders_ok) return false;

        D3D11_BUFFER_DESC cb{};
        cb.ByteWidth=sizeof(Frame);
        cb.Usage=D3D11_USAGE_DEFAULT;
        cb.BindFlags=D3D11_BIND_CONSTANT_BUFFER;
        if (FAILED(device->CreateBuffer(&cb,nullptr,constants.put()))) return false;
        const auto& beam_data=beam_lookup();
        const auto& gamma_data=gamma_lookup();
        initialized=beam.create(device.p,beam_data.data(),beam_data.size()) &&
                    gamma.create(device.p,gamma_data.data(),gamma_data.size());
        return initialized;
    }

    bool resize(int sw,int sh,int w,int h,int ox,int oy) {
        const std::array<int,6> next{sw,sh,w,h,ox,oy};
        if (next==geometry) return true;
        geometry={};
        if (ox<0 || oy<0) return false;
        low_w=(w+ox%4+3)/4;
        low_h=(h+oy%4+3)/4;
        const int tap_count=h<3*sh ? 8*int(std::ceil(double(sh)/h)) : 1;
        // Keep inputs bounded to the same practical desktop extents as SDL.
        if (size_t(tap_count)*h>8*D3D11_REQ_TEXTURE2D_U_OR_V_DIMENSION) return false;
        std::vector<std::array<int,2>> tv(size_t(tap_count)*h);
        const double off=h==2*sh ? -0.25 : 0;
        const double lines_per_pixel=double(sh)/h;
        for (int y=0;y<h;++y) for (int t=0;t<tap_count;++t) {
            const double position=(y+(t+0.5)/tap_count)*lines_per_pixel+off;
            const int line=int(std::floor(position));
            const int phase=int(std::lround((position-line)*phases));
            tv[size_t(y)*tap_count+t]={clip(line,sh),std::abs(phase-phases/2)};
        }

        std::vector<Column> cv(w);
        std::vector<float> border_x(w);
        const float hypot=std::hypot(float(w),float(h));
        const float aspect_x=w/hypot;
        auto nearest=[&](int x) { return clip(int((clip(x,w)+0.5)*sw/w),sw); };
        for (int x=0;x<w;++x) {
            const float u=(x+0.5f)/w;
            const float theta=triangle((x+ox+0.5f)/triad-0.25f);
            const float p=1/std::expm1(quake::phosphor_thickness[0]);
            const float alpha=std::exp((theta-0.5f)*quake::phosphor_sharpness[0]);
            const auto s=sample((x+ox%4+0.5f)/4-0.5f,low_w);
            cv[x]={nearest(x-1),nearest(x),nearest(x+1),s.a,s.b,s.fraction,std::sqrt(alpha/(alpha+p))};
            border_x[x]=float(std::max(0.,1-std::min(u,1-u)*aspect_x/quake::border_size));
        }
        std::vector<Row> rv(h);
        std::vector<float> bv;
        auto make_border_row=[&](float edge_y) {
            const int start=static_cast<int>(bv.size());
            for (const float edge_x:border_x) {
                float factor=-1;
                if (edge_x>0 || edge_y>0) {
                    const float edge=std::max(0.f,1-std::hypot(edge_x,edge_y));
                    factor=std::min(1.f,float(quake::border_compress)*edge*edge);
                }
                bv.push_back(factor);
            }
            return start;
        };
        const int middle=make_border_row(0);
        for (int y=0;y<h;++y) {
            const float v=(y+0.5f)/h;
            const float edge_y=std::max(0.,1-std::min(v,1-v)*(h/hypot)/quake::border_size);
            const auto s=sample((y+oy%4+0.5f)/4-0.5f,low_h);
            rv[y]={s.a,s.b,s.fraction,edge_y>0 ? make_border_row(edge_y) : middle};
        }

        if (!columns.create(device.p,cv.data(),cv.size()) || !rows.create(device.p,rv.data(),rv.size()) ||
            !taps.create(device.p,tv.data(),tv.size()) || !borders.create(device.p,bv.data(),bv.size())) return false;

        constexpr auto rgba32=DXGI_FORMAT_R32G32B32A32_FLOAT;
        if (!source.create(device.p,sw,sh,DXGI_FORMAT_R32_UINT,false) ||
            !beam_or_horizontal.create(device.p,w,h,rgba32,true) ||
            !bright.create(device.p,w,h,rgba32,true) || !residual.create(device.p,w,h,rgba32,true) ||
            !down.create(device.p,low_w,low_h,rgba32,true) || !diffuse_v.create(device.p,low_w,low_h,rgba32,true) ||
            !diffuse.create(device.p,low_w,low_h,rgba32,true) ||
            !result.create(device.p,w,h,DXGI_FORMAT_R8G8B8A8_UNORM,true)) return false;

        const float sigma=std::max(0.01f,-0.05168f+triad*(0.6113f-1.122f*std::sqrt(0.000416f+1/256.f)));
        const float center=std::min(std::exp(std::exp(0.34834841246f/(sigma-0.08605872607f))),0.39933457634f/sigma);
        const Kernel bloom_weights(sigma,21), scatter_weights(1.7533203125f,4);
        Frame f{{w,h,low_w,low_h},{ox%4,oy%4,tap_count,int(bloom_weights.weights.size())-1},
                {center,1/(center==1?1e-6f:1-center),amplify,float(quake::levels_contrast)},
                {float(quake::diffusion_weight),float(quake::bloom_excess),float(1-quake::bloom_excess),1.f/tap_count}};
        std::copy(scatter_weights.weights.begin(),scatter_weights.weights.end(),f.scatter);
        std::copy(bloom_weights.weights.begin(),bloom_weights.weights.end(),f.bloom);
        context->UpdateSubresource(constants.p,0,nullptr,&f,0,0);
        geometry=next;
        return true;
    }

    void pass(Pass which,int w,int h,Texture* a,Texture* b,Texture* c,Texture& out,Texture* extra=nullptr) {
        ID3D11ShaderResourceView* srvs[]={
            which==Beam ? source.srv.p : nullptr,a?a->srv.p:nullptr,b?b->srv.p:nullptr,c?c->srv.p:nullptr,
            columns.srv.p,rows.srv.p,taps.srv.p,beam.srv.p,gamma.srv.p,borders.srv.p};
        ID3D11UnorderedAccessView* uavs[]={out.uav.p,extra?extra->uav.p:nullptr};
        context->CSSetShader(shaders[which].p,nullptr,0);
        context->CSSetShaderResources(0,10,srvs);
        context->CSSetUnorderedAccessViews(0,2,uavs,nullptr);
        context->Dispatch((w+15)/16,(h+15)/16,1);
        ID3D11ShaderResourceView* null_srvs[10]{};
        ID3D11UnorderedAccessView* null_uavs[2]{};
        context->CSSetShaderResources(0,10,null_srvs);
        context->CSSetUnorderedAccessViews(0,2,null_uavs,nullptr);
    }

    ID3D11Texture2D* draw(const uint32_t* pixels,int sw,int sh,int w,int h,int ox,int oy) {
        constexpr int max_dim=D3D11_REQ_TEXTURE2D_U_OR_V_DIMENSION;
        if (!pixels || sw<1 || sw>max_dim || sh<1 || sh>max_dim ||
            w<1 || w>max_dim || h<1 || h>max_dim ||
            !initialize() || !resize(sw,sh,w,h,ox,oy)) return nullptr;
        context->UpdateSubresource(source.texture.p,0,nullptr,pixels,sw*sizeof(uint32_t),0);
        context->CSSetConstantBuffers(0,1,&constants.p);
        pass(Beam,w,h,nullptr,nullptr,nullptr,beam_or_horizontal);
        pass(Down,low_w,low_h,&beam_or_horizontal,nullptr,nullptr,down);
        pass(DiffuseV,low_w,low_h,&down,nullptr,nullptr,diffuse_v);
        pass(DiffuseH,low_w,low_h,&diffuse_v,nullptr,nullptr,diffuse);
        pass(Bright,w,h,&down,&beam_or_horizontal,nullptr,bright,&residual);
        pass(BloomH,w,h,&bright,nullptr,nullptr,beam_or_horizontal);
        pass(Compose,w,h,&beam_or_horizontal,&residual,&diffuse,result);
        context->CSSetShader(nullptr,nullptr,0);
        ID3D11Buffer* empty=nullptr;
        context->CSSetConstantBuffers(0,1,&empty);
        return result.texture.p;
    }
};

D3D11Royale::D3D11Royale(ID3D11Device* device) : state(std::make_unique<State>(device)) {}
D3D11Royale::~D3D11Royale()=default;

ID3D11Texture2D* D3D11Royale::render(const uint32_t* xrgb,int sw,int sh,int w,int h,int x,int y) noexcept {
    try {
        return state->draw(xrgb,sw,sh,w,h,x,y);
    } catch (...) {
        return nullptr;
    }
}
} // namespace crt
