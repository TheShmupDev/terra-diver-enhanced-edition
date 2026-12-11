#pragma once
#include <SDL3/SDL.h>
#include <SDL3/SDL_opengl.h>
#include <cstring>
#include <cmath>
#include <new>
#include <string>
#include "crt_royale_gl_data.h"
#include "crt_filters.h"

namespace crt {
// Compatibility OpenGL (SDL desktop renderer). SDL owns both the context and
// final texture. Never change the window/context, swap, or read back gameplay.
class OpenGlCrt {
public:
    bool draw(SDL_Renderer* ren, const Uint32* pixels, int sw, int sh, int w, int h,
              int x, const SDL_FRect& dest, bool dirty, Mode filter, int y = 0) {
        const char* driver = SDL_GetRendererName(ren);
        const bool royale = filter == Mode::Royale, lite = filter == Mode::LottesLite;
        const bool pvm = filter == Mode::Pvm, full = filter == Mode::Lottes;
        const unsigned mode = 1u << unsigned(filter);
        if (!driver || std::strcmp(driver, "opengl") || (failed_ & mode) || w <= 0 || h <= 0 ||
            sw <= 0 || sh <= 0) return false;
        const int taps = h < 3 * sh ? 8 * int(std::ceil(double(sh) / h)) : 1;
        if ((full || royale) && taps > 32) return false;
        const auto fail = [&] { failed_ |= mode; return false; };
        if (renderer_ && renderer_ != ren) return false;
        const bool output_changed = !out_ || w != width_ || h != height_;
        if (out_ && output_changed) { SDL_DestroyTexture(out_); out_ = nullptr; }
        if (!out_) {
            out_ = SDL_CreateTexture(ren, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC, w, h);
            if (!out_ || !SDL_SetTextureBlendMode(out_, SDL_BLENDMODE_NONE) ||
                !SDL_SetTextureScaleMode(out_, SDL_SCALEMODE_NEAREST)) return fail();
            const auto props = SDL_GetTextureProperties(out_);
            target_ = GLenum(SDL_GetNumberProperty(props, SDL_PROP_TEXTURE_OPENGL_TEXTURE_TARGET_NUMBER, 0));
            output_ = GLuint(SDL_GetNumberProperty(props, SDL_PROP_TEXTURE_OPENGL_TEXTURE_NUMBER, 0));
            if ((target_ != GL_TEXTURE_2D && target_ != GL_TEXTURE_RECTANGLE_ARB) || !output_) return fail();
            renderer_ = ren;
            width_ = w; height_ = h;
            dirty = true;
        }
        if (dirty || rendered_mode_ != mode || sw != source_w_ || sh != source_h_ || x != x_ || (royale && y != y_)) {
            if (!SDL_FlushRenderer(ren)) return fail();
            const auto current = SDL_GL_GetCurrentContext();
            if (!current || SDL_GL_GetCurrentWindow() != SDL_GetRenderWindow(ren) ||
                (context_ && context_ != current)) return fail();
            context_ = current;
            const bool starting = output_changed || !program_ || sw != source_w_ || sh != source_h_ || rendered_mode_ != mode ||
                                  (royale && royale_.key!=std::array<int,6>{sw,sh,w,h,x,y});
            if (!program_ && !init()) { failed_ = ~0u; return false; }
            if (pvm && !pvm_program_) {
                pvm_program_ = link(pvm_fragment);
                if (!pvm_program_) return fail();
                pvm_dims_ = GetUniformLocation(pvm_program_, "dims");
                pvm_phase_ = GetUniformLocation(pvm_program_, "phase");
                if (pvm_dims_ < 0 || pvm_phase_ < 0) return fail();
            }
            if (full && !full_program_) {
                if (!SDL_GL_ExtensionSupported("GL_ARB_texture_float")) return fail();
                horizontal_program_ = link(full_horizontal);
                full_program_ = link(full_vertical);
                GenTextures(1, &horizontal_);
                if (!horizontal_program_ || !full_program_ || !horizontal_) return fail();
                horizontal_dims_ = GetUniformLocation(horizontal_program_, "dims");
                full_dims_ = GetUniformLocation(full_program_, "dims");
                full_phase_ = GetUniformLocation(full_program_, "phase");
                full_taps_ = GetUniformLocation(full_program_, "taps");
                if (horizontal_dims_ < 0 || full_dims_ < 0 || full_phase_ < 0 || full_taps_ < 0) return fail();
            }
            if (royale && !royale_.passes[0].program) {
                try { if (!setup_royale()) return fail(); }
                catch (const std::bad_alloc&) { return fail(); }
            }
            if (starting) for (int n = 0; n < 8 && GetError() != GL_NO_ERROR; ++n) {}
            GLint previous_fbo, previous_program, previous_unit;
            GetIntegerv(GL_FRAMEBUFFER_BINDING_EXT, &previous_fbo);
            GetIntegerv(GL_CURRENT_PROGRAM, &previous_program);
            GetIntegerv(GL_ACTIVE_TEXTURE, &previous_unit);
            PushAttrib(GL_COLOR_BUFFER_BIT | GL_ENABLE_BIT | GL_TEXTURE_BIT | GL_VIEWPORT_BIT);
            PushClientAttrib(GL_CLIENT_PIXEL_STORE_BIT);
            BindFramebuffer(GL_FRAMEBUFFER_EXT, fbo_);
            active_texture_(GL_TEXTURE0);
            BindTexture(GL_TEXTURE_2D, source_);
            PixelStorei(GL_UNPACK_ALIGNMENT, 4); PixelStorei(GL_UNPACK_ROW_LENGTH, 0);
            PixelStorei(GL_UNPACK_SKIP_PIXELS, 0); PixelStorei(GL_UNPACK_SKIP_ROWS, 0);
            if (sw != source_w_ || sh != source_h_ || source_raw_ != (royale || pvm)) {
                TexImage2D(GL_TEXTURE_2D, 0, (royale || pvm) ? GL_RGBA8 : GL_SRGB8_ALPHA8, sw, sh, 0, GL_BGRA, GL_UNSIGNED_BYTE, nullptr);

                TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
                TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
                source_raw_ = royale || pvm;
            }
            if (starting) {
                TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, lite ? GL_LINEAR : GL_NEAREST);
                TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, lite ? GL_LINEAR : GL_NEAREST);
            }
            TexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, sw, sh, GL_BGRA, GL_UNSIGNED_BYTE, pixels);
            Disable(GL_SCISSOR_TEST); Disable(GL_BLEND); Disable(GL_DEPTH_TEST); Disable(GL_STENCIL_TEST);
            Disable(GL_CULL_FACE); Disable(GL_DITHER);
            if (srgb_target_) Disable(GL_FRAMEBUFFER_SRGB_EXT);
            ColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
            bool ready = true;
            if (royale) {
                try { ready = draw_royale(sw,sh,w,h,x,y,taps); }
                catch (const std::bad_alloc&) { ready = false; }
                // A failed Bright/Compose pass may leave this FBO in MRT
                // mode. Do not poison subsequent Lottes draws or SDL state.
                constexpr GLenum final_attachment = GL_COLOR_ATTACHMENT0_EXT;
                FramebufferTexture2D(GL_FRAMEBUFFER_EXT,GL_COLOR_ATTACHMENT1_EXT,GL_TEXTURE_2D,0,0);
                DrawBuffers(1,&final_attachment);
            } else {
                if (full) {
                    if (w != horizontal_w_ || sh != horizontal_h_) {
                        BindTexture(GL_TEXTURE_2D, horizontal_);
                        TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA32F_ARB, w, 2 * sh, 0, GL_RGBA, GL_FLOAT, nullptr);
                        TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
                        TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
                        TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
                        TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
                        horizontal_w_ = w; horizontal_h_ = sh;
                    }
                    FramebufferTexture2D(GL_FRAMEBUFFER_EXT, GL_COLOR_ATTACHMENT0_EXT, GL_TEXTURE_2D, horizontal_, 0);
                    ready = CheckFramebufferStatus(GL_FRAMEBUFFER_EXT) == GL_FRAMEBUFFER_COMPLETE_EXT;
                    if (ready) {
                        BindTexture(GL_TEXTURE_2D, source_);
                        Viewport(0, 0, w, sh * 2);
                        UseProgram(horizontal_program_);
                        Uniform4f(horizontal_dims_, float(sw), float(sh), float(w), float(h));
                        triangle();
                        BindTexture(GL_TEXTURE_2D, horizontal_);
                    }
                }
                FramebufferTexture2D(GL_FRAMEBUFFER_EXT, GL_COLOR_ATTACHMENT0_EXT, target_, output_, 0);
                ready = ready && CheckFramebufferStatus(GL_FRAMEBUFFER_EXT) == GL_FRAMEBUFFER_COMPLETE_EXT;
                if (ready) {
                    Viewport(0, 0, w, h);
                    UseProgram(pvm ? pvm_program_ : lite ? program_ : full_program_);
                    Uniform4f(pvm ? pvm_dims_ : lite ? dims_ : full_dims_, float(sw), float(sh), float(w), float(h));
                    Uniform1f(pvm ? pvm_phase_ : lite ? phase_ : full_phase_, float((x % 3 + 3) % 3));
                    if (full) Uniform1f(full_taps_, float(taps));
                    triangle();
                }
            }
            FramebufferTexture2D(GL_FRAMEBUFFER_EXT,GL_COLOR_ATTACHMENT0_EXT,GL_TEXTURE_2D,0,0);
            UseProgram(GLuint(previous_program));
            BindFramebuffer(GL_FRAMEBUFFER_EXT, GLuint(previous_fbo));
            PopClientAttrib(); PopAttrib();
            active_texture_(GLenum(previous_unit));
            if (!ready || (starting && GetError() != GL_NO_ERROR)) return fail();
            source_w_ = sw; source_h_ = sh; x_ = x; y_ = y; rendered_mode_ = mode;
        }
        return SDL_RenderTexture(ren, out_, nullptr, &dest) || fail();
    }

    // In the host this is called before SDL/context shutdown. On a lost
    // context SDL and the driver own native teardown; never delete in a
    // different renderer context.
    void close() {
        if (renderer_ && SDL_FlushRenderer(renderer_) && context_ && SDL_GL_GetCurrentContext() == context_) {
            if (source_ && DeleteTextures) DeleteTextures(1, &source_);
            if (horizontal_ && DeleteTextures) DeleteTextures(1, &horizontal_);
            if (fbo_ && DeleteFramebuffers) DeleteFramebuffers(1, &fbo_);
            if (program_ && DeleteProgram) DeleteProgram(program_);
            if (pvm_program_ && DeleteProgram) DeleteProgram(pvm_program_);
            if (full_program_ && DeleteProgram) DeleteProgram(full_program_);
            if (horizontal_program_ && DeleteProgram) DeleteProgram(horizontal_program_);
            if (DeleteTextures) DeleteTextures(int(royale_.tex.size()), royale_.tex.data());
            if (DeleteProgram) for (auto& pass : royale_.passes) if (pass.program) DeleteProgram(pass.program);
        }
        if (out_) SDL_DestroyTexture(out_);
        renderer_ = nullptr;
        context_ = nullptr;
        out_ = nullptr;
        program_ = source_ = fbo_ = output_ = 0;
        width_ = height_ = source_w_ = source_h_ = 0;
        pvm_program_ = full_program_ = horizontal_program_ = horizontal_ = 0;
        horizontal_w_ = horizontal_h_ = 0;
        failed_ = rendered_mode_ = 0;
        source_raw_ = false;
        royale_ = {};
    }

private:
    static constexpr const char* vertex = R"GLSL(#version 120
void main() { gl_Position = gl_Vertex; }
)GLSL";
    // Same two-tap filter, sRGB interpolation, beam and grille as crt::lite.
    // Low framebuffer row is SDL's top texture row, as for ordinary uploads.
    static constexpr const char* fragment = R"GLSL(#version 120
uniform sampler2D source;
uniform vec4 dims;
uniform float phase;
void main() {
    vec2 p = floor(gl_FragCoord.xy);
    vec2 pos = (p + .5) * dims.xy / dims.zw - .5;
    vec2 base = floor(pos), f = fract(pos);
    float t = f.x;
    float u = (base.x + .5 + t*t*t*(t*(t*6.-15.)+10.)) / dims.x;
    vec2 rows = (clamp(base.y + vec2(0.,1.), 0., dims.y-1.) + .5) / dims.y;
    vec2 beam = .5 + .5 * cos(min(vec2(.5), vec2(f.y,1.-f.y)*.75) * 6.28318530718);
    vec3 c = texture2D(source, vec2(u, rows.x)).rgb * beam.x +
             texture2D(source, vec2(u, rows.y)).rgb * beam.y;
    float stripe = mod(p.x + phase, 3.);
    c *= mix(vec3(1.), vec3(.5), 1. - step(vec3(.5), abs(vec3(0.,1.,2.) - stripe)));
    float y = (0.18 / (.75 * .875) - .18) / (.82 * (0.18 / (.75 * .875)));
    c = clamp(c / (max(c.r, max(c.g,c.b))*y + (1.-y)), 0., 1.);
    c = floor(c * 4096. + .5) / 4096.;
    gl_FragColor = vec4(mix(12.92*c, 1.055*pow(c, vec3(1./2.4))-.055, step(vec3(.0031308),c)), 1.);
}
)GLSL";
#include "crt_pvm_gl.inc"
#include "crt_lottes_gl_shader.inc"
#include "crt_royale_gl.inc"
    void triangle() {
        Begin(GL_TRIANGLES);
        Vertex2f(-1.f, -1.f); Vertex2f(3.f, -1.f); Vertex2f(-1.f, 3.f);
        End();
    }
    template<class T> static bool get(T& fn, const char* name) {
        fn = reinterpret_cast<T>(SDL_GL_GetProcAddress(name));
        return fn != nullptr;
    }
    bool init() {
        if (!SDL_GL_ExtensionSupported("GL_EXT_framebuffer_object") ||
            !SDL_GL_ExtensionSupported("GL_EXT_texture_sRGB")) return false;
#define CRT_GL(name) if (!get(name, "gl" #name)) return false
        CRT_GL(GetIntegerv); CRT_GL(PushAttrib); CRT_GL(PopAttrib); CRT_GL(PushClientAttrib); CRT_GL(PopClientAttrib);
        CRT_GL(GetError); CRT_GL(DeleteTextures); CRT_GL(BindTexture); CRT_GL(GenTextures); CRT_GL(TexImage2D); CRT_GL(TexSubImage2D); CRT_GL(TexParameteri);
        CRT_GL(PixelStorei); CRT_GL(ColorMask); CRT_GL(Viewport); CRT_GL(Disable); CRT_GL(Begin); CRT_GL(Vertex2f); CRT_GL(End);
        CRT_GL(CreateShader); CRT_GL(ShaderSource); CRT_GL(CompileShader); CRT_GL(GetShaderiv); CRT_GL(DeleteShader);
        CRT_GL(CreateProgram); CRT_GL(DeleteProgram); CRT_GL(AttachShader); CRT_GL(LinkProgram); CRT_GL(GetProgramiv); CRT_GL(UseProgram);
        CRT_GL(GetUniformLocation); CRT_GL(Uniform1f); CRT_GL(Uniform4f);
#undef CRT_GL
        if (!get(active_texture_, "glActiveTexture") || !get(GenFramebuffers, "glGenFramebuffersEXT") ||
            !get(DeleteFramebuffers, "glDeleteFramebuffersEXT") || !get(BindFramebuffer, "glBindFramebufferEXT") || !get(FramebufferTexture2D, "glFramebufferTexture2DEXT") ||
            !get(CheckFramebufferStatus, "glCheckFramebufferStatusEXT")) return false;
        srgb_target_ = SDL_GL_ExtensionSupported("GL_EXT_framebuffer_sRGB") ||
                       SDL_GL_ExtensionSupported("GL_ARB_framebuffer_sRGB");
        program_ = link(fragment);
        if (!program_) return false;
        dims_ = GetUniformLocation(program_, "dims"); phase_ = GetUniformLocation(program_, "phase");
        GenTextures(1, &source_); GenFramebuffers(1, &fbo_);
        return source_ && fbo_ && dims_ >= 0 && phase_ >= 0;
    }
    GLuint link(const char* code) {
        const GLuint vs = compile(GL_VERTEX_SHADER, vertex), fs = compile(GL_FRAGMENT_SHADER, code);
        GLuint program = 0;
        if (vs && fs) {
            program = CreateProgram();
            AttachShader(program, vs); AttachShader(program, fs); LinkProgram(program);
            GLint linked = GL_FALSE;
            GetProgramiv(program, GL_LINK_STATUS, &linked);
            if (!linked) { DeleteProgram(program); program = 0; }
        }
        if (vs) DeleteShader(vs);
        if (fs) DeleteShader(fs);
        return program;
    }
    GLuint compile(GLenum type, const char* code) {
        const GLuint shader = CreateShader(type);
        if (!shader) return 0;
        ShaderSource(shader, 1, &code, nullptr);
        CompileShader(shader);
        GLint ok;
        GetShaderiv(shader, GL_COMPILE_STATUS, &ok);
        if (ok) return shader;
        DeleteShader(shader);
        return 0;
    }
#define CRT_PROC(name) decltype(&gl##name) name = nullptr;
    CRT_PROC(GetIntegerv) CRT_PROC(PushAttrib) CRT_PROC(PopAttrib) CRT_PROC(PushClientAttrib) CRT_PROC(PopClientAttrib)
    CRT_PROC(GetError) CRT_PROC(DeleteTextures) CRT_PROC(BindTexture) CRT_PROC(GenTextures) CRT_PROC(TexImage2D) CRT_PROC(TexSubImage2D) CRT_PROC(TexParameteri)
    CRT_PROC(PixelStorei) CRT_PROC(ColorMask) CRT_PROC(Viewport) CRT_PROC(Disable) CRT_PROC(Begin) CRT_PROC(Vertex2f) CRT_PROC(End)
#undef CRT_PROC
    PFNGLACTIVETEXTUREPROC active_texture_ = nullptr;
    PFNGLDELETEPROGRAMPROC DeleteProgram = nullptr;
    PFNGLCREATEPROGRAMPROC CreateProgram = nullptr; PFNGLCREATESHADERPROC CreateShader = nullptr;
    PFNGLSHADERSOURCEPROC ShaderSource = nullptr; PFNGLCOMPILESHADERPROC CompileShader = nullptr;
    PFNGLGETSHADERIVPROC GetShaderiv = nullptr; PFNGLDELETESHADERPROC DeleteShader = nullptr;
    PFNGLATTACHSHADERPROC AttachShader = nullptr; PFNGLLINKPROGRAMPROC LinkProgram = nullptr;
    PFNGLGETPROGRAMIVPROC GetProgramiv = nullptr; PFNGLUSEPROGRAMPROC UseProgram = nullptr;
    PFNGLGETUNIFORMLOCATIONPROC GetUniformLocation = nullptr; PFNGLUNIFORM1FPROC Uniform1f = nullptr;
    PFNGLUNIFORM4FPROC Uniform4f = nullptr;
    PFNGLGENFRAMEBUFFERSEXTPROC GenFramebuffers = nullptr; PFNGLBINDFRAMEBUFFEREXTPROC BindFramebuffer = nullptr;
    PFNGLFRAMEBUFFERTEXTURE2DEXTPROC FramebufferTexture2D = nullptr;
    PFNGLCHECKFRAMEBUFFERSTATUSEXTPROC CheckFramebufferStatus = nullptr;
    PFNGLDELETEFRAMEBUFFERSEXTPROC DeleteFramebuffers = nullptr;
    SDL_Renderer* renderer_ = nullptr;
    SDL_GLContext context_ = nullptr;
    SDL_Texture* out_ = nullptr;
    GLuint program_ = 0, source_ = 0, fbo_ = 0, output_ = 0;
    GLenum target_ = 0;
    GLint dims_ = -1, phase_ = -1;
    int width_ = 0, height_ = 0, source_w_ = 0, source_h_ = 0, x_ = 0, y_ = 0;
    GLuint pvm_program_ = 0;
    GLint pvm_dims_ = -1, pvm_phase_ = -1;
    GLuint full_program_ = 0, horizontal_program_ = 0, horizontal_ = 0;
    GLint horizontal_dims_ = -1, full_dims_ = -1, full_phase_ = -1, full_taps_ = -1;
    int horizontal_w_ = 0, horizontal_h_ = 0;
    unsigned failed_ = 0, rendered_mode_ = 0;
    bool srgb_target_ = false, source_raw_ = false;
};
} // namespace crt
