    // Seven Royale passes, using the same SDL-owned context and final
    // texture as Lottes. Intermediates are GPU-only, including the two
    // simultaneous bright/residual outputs.
    static constexpr const char* royale_shader =
#include "crt_royale_gl_shader.inc"
    ;
    enum RoyaleTex { Beam, Bright, Residual, Down, DiffuseV, Diffuse, Lut, Columns, Rows, RoyaleTextures };
    struct RoyalePass {
        GLuint program = 0;
        GLint a, b, c, lut, columns, rows, dims, sizes, shape, gain, blend, scatter, bloom;
    };
    struct Royale {
        std::array<RoyalePass,7> passes{};
        std::array<GLuint,RoyaleTextures> tex{};
        std::array<int,6> key{};
        std::array<float,4> gain{};
        std::array<float,5> scatter{};
        std::array<float,22> bloom{};
        int radius = 0;
    } royale_;

    bool setup_royale() {
        if (!SDL_GL_ExtensionSupported("GL_ARB_texture_float") ||
            (!get(DrawBuffers, "glDrawBuffers") && !get(DrawBuffers, "glDrawBuffersARB"))) return false;
        if (!get(Uniform1i, "glUniform1i") || !get(Uniform1fv, "glUniform1fv") ||
            !get(Uniform3f, "glUniform3f")) return false;
        GLint buffers = 0;
        GetIntegerv(GL_MAX_DRAW_BUFFERS, &buffers);
        if (buffers < 2) return false;
        for (int p=0;p<int(royale_.passes.size());++p) {
            auto& pass=royale_.passes[p];
            const std::string shader = "#version 120\n#define PASS "+std::to_string(p)+"\n"+royale_shader;
            pass.program=link(shader.c_str());
            if (!pass.program) return false;
            const auto uniform=[&](const char* name) { return GetUniformLocation(pass.program,name); };
            pass.a=uniform("a"); pass.b=uniform("b"); pass.c=uniform("c");
            pass.lut=uniform("lut"); pass.columns=uniform("columns"); pass.rows=uniform("rows");
            pass.dims=uniform("dims"); pass.sizes=uniform("sizes"); pass.shape=uniform("shape");
            pass.gain=uniform("gain"); pass.blend=uniform("blend");
            pass.scatter=uniform("scatter[0]"); pass.bloom=uniform("bloom[0]");
        }
        GenTextures(int(royale_.tex.size()),royale_.tex.data());
        return std::all_of(royale_.tex.begin(),royale_.tex.end(),[](auto id){return id!=0;});
    }

    void royale_texture(GLuint id, GLint format, int w, int h, GLenum layout, const float* data) {
        BindTexture(GL_TEXTURE_2D,id);
        TexImage2D(GL_TEXTURE_2D,0,format,w,h,0,layout,GL_FLOAT,data);
        TexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);
        TexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
        TexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
        TexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
    }

    bool draw_royale(int sw,int sh,int w,int h,int x,int y,int taps) {
        using namespace royale_gl;
        const int xbin=(x%4+4)%4, ybin=(y%4+4)%4;
        const int low_w=(w+xbin+3)/4, low_h=(h+ybin+3)/4;
        const std::array<int,6> key{sw,sh,w,h,x,y};
        auto& t=royale_.tex;
        if (royale_.key != key) {
            // Upload invariant geometry only after the output/input size or
            // raster origin changes. Pixel filtering stays off the CPU.
            const Geometry geometry(sw,sh,w,h,x,taps);
            const bool first=royale_.key[2]==0;
            if (first) royale_texture(t[Lut],GL_LUMINANCE32F_ARB,766,65,GL_LUMINANCE,beam_lookup().data());
            if (first || w!=royale_.key[2] || h!=royale_.key[3])
                for (int i : {Beam,Bright,Residual}) royale_texture(t[i],GL_RGBA32F_ARB,w,h,GL_RGBA,nullptr);
            if (first || low_w!=(royale_.key[2]+(royale_.key[4]%4+4)%4+3)/4 ||
                         low_h!=(royale_.key[3]+(royale_.key[5]%4+4)%4+3)/4)
                for (int i : {Down,DiffuseV,Diffuse}) royale_texture(t[i],GL_RGBA32F_ARB,low_w,low_h,GL_RGBA,nullptr);
            royale_texture(t[Columns],GL_RGBA32F_ARB,w,1,GL_RGBA,geometry.columns[0].data());
            royale_texture(t[Rows],GL_RGBA32F_ARB,taps,h,GL_RGBA,geometry.rows[0].data());
            royale_.gain=geometry.gain; royale_.scatter=geometry.scatter; royale_.bloom=geometry.bloom;
            royale_.radius=geometry.radius;
            if (GetError()!=GL_NO_ERROR) return false;
            royale_.key=key;
        }
        const auto sampler=[&](int index, GLint location, GLuint texture) {
            if (location < 0) return;
            active_texture_(GL_TEXTURE0+index); BindTexture(GL_TEXTURE_2D,texture); Uniform1i(location,index);
        };
        const auto pass=[&](int index, GLuint input_a, GLuint input_b, GLuint input_c,
                             GLuint output, int width, int height, GLenum target=GL_TEXTURE_2D, GLuint second=0) {
            constexpr GLenum attachments[]{GL_COLOR_ATTACHMENT0_EXT,GL_COLOR_ATTACHMENT1_EXT};
            FramebufferTexture2D(GL_FRAMEBUFFER_EXT,attachments[0],target,output,0);
            FramebufferTexture2D(GL_FRAMEBUFFER_EXT,attachments[1],GL_TEXTURE_2D,second,0);
            DrawBuffers(second?2:1,attachments);
            if (CheckFramebufferStatus(GL_FRAMEBUFFER_EXT)!=GL_FRAMEBUFFER_COMPLETE_EXT) return false;
            const auto& q=royale_.passes[index];
            UseProgram(q.program);
            sampler(0,q.a,input_a); sampler(1,q.b,input_b); sampler(2,q.c,input_c);
            sampler(3,q.lut,t[Lut]); sampler(4,q.columns,t[Columns]); sampler(5,q.rows,t[Rows]);
            Uniform4f(q.dims,float(w),float(h),float(low_w),float(low_h));
            Uniform4f(q.sizes,float(sw),float(sh),float(taps),float(royale_.radius));
            Uniform4f(q.shape,float(xbin),float(ybin),float(quake::border_size),float(quake::border_compress));
            Uniform4f(q.gain,royale_.gain[0],royale_.gain[1],royale_.gain[2],royale_.gain[3]);
            Uniform3f(q.blend,float(quake::diffusion_weight),float(quake::bloom_excess),float(1-quake::bloom_excess));
            Uniform1fv(q.scatter,int(royale_.scatter.size()),royale_.scatter.data());
            Uniform1fv(q.bloom,int(royale_.bloom.size()),royale_.bloom.data());
            Viewport(0,0,width,height);
            triangle();
            return true;
        };
        return pass(0,source_,0,0,t[Beam],w,h) &&
               pass(1,t[Beam],0,0,t[Down],low_w,low_h) &&
               pass(2,t[Down],0,0,t[DiffuseV],low_w,low_h) &&
               pass(3,t[DiffuseV],0,0,t[Diffuse],low_w,low_h) &&
               pass(4,t[Down],t[Beam],0,t[Bright],w,h,GL_TEXTURE_2D,t[Residual]) &&
               pass(5,t[Bright],0,0,t[Beam],w,h) &&
               pass(6,t[Beam],t[Residual],t[Diffuse],output_,w,h,target_);
    }

    PFNGLDRAWBUFFERSPROC DrawBuffers=nullptr;
    PFNGLUNIFORM1IPROC Uniform1i=nullptr;
    PFNGLUNIFORM1FVPROC Uniform1fv=nullptr;
    PFNGLUNIFORM3FPROC Uniform3f=nullptr;
