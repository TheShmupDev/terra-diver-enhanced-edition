#pragma once
// Same fixed reference preset and beam profile as the CPU/D3D11 Royale.
#include "crt_sampling.h"
#include "quake_royale.h"
#include <array>
#include <vector>

namespace crt::royale_gl {
constexpr int phases = 128;
constexpr int levels_3tap = 3*255;
constexpr float triad = 2560.f / quake::mask_num_triads_across;
constexpr float amplify = (255.f/53)*2*quake::levels_contrast;
static_assert(quake::beam_shape_mode == 2 && quake::scanline_thickness == 4 && quake::mask_type == 3 &&
              quake::mask_size_param == 1 && quake::enable_interlacing == 0 && quake::geom_mode_runtime == 0 &&
              quake::rec709_decode_enabled && quake::rec709_encode_enabled &&
              quake::preblur_sampling_radius[0] == 1 && quake::preblur_sampling_radius[1] == 0);

inline const auto& beam_lookup() {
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

struct Geometry {
    std::vector<std::array<float,4>> columns, rows;
    std::array<float,4> gain{};
    std::array<float,5> scatter{};
    std::array<float,22> bloom{};
    int radius = 0;
    Geometry(int sw,int sh,int w,int h,int x,int taps) : columns(w), rows(size_t(h)*taps) {
        auto nearest = [&](int u) { return clip(int((clip(u,w)+.5)*sw/w),sw); };
        const float p=1/std::expm1(quake::phosphor_thickness[0]);
        for (int u=0;u<w;++u) {
            const float theta=triangle((u+x+.5f)/triad-.25f);
            const float alpha=std::exp((theta-.5f)*quake::phosphor_sharpness[0]);
            columns[u]={float(nearest(u-1)),float(nearest(u)),float(nearest(u+1)),std::sqrt(alpha/(alpha+p))};
        }
        const double off=h==2*sh ? -.25 : 0.;
        const double ratio=double(sh)/h;
        for (int y=0;y<h;++y) for(int n=0;n<taps;++n) {
            const double position=(y+(n+.5)/taps)*ratio+off;
            const int line=int(std::floor(position));
            const int phase=int(std::lround((position-line)*phases));
            rows[size_t(y)*taps+n]={float(clip(line,sh)),float(std::abs(phase-phases/2)),0.f,0.f};
        }
        const float sigma=std::max(0.01f,-0.05168f+triad*(0.6113f-1.122f*std::sqrt(0.000416f+1/256.f)));
        const float center=std::min(std::exp(std::exp(0.34834841246f/(sigma-0.08605872607f))),0.39933457634f/sigma);
        const Kernel bloom_weights(sigma,21), scatter_weights(1.7533203125f,4);
        gain={center,1.f/(center==1.f?1e-6f:1.f-center),amplify,float(quake::levels_contrast)};
        radius=int(bloom_weights.weights.size())-1;
        std::copy(scatter_weights.weights.begin(),scatter_weights.weights.end(),scatter.begin());
        std::copy(bloom_weights.weights.begin(),bloom_weights.weights.end(),bloom.begin());
    }
};
} // namespace crt::royale_gl
