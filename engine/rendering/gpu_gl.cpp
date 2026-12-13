// engine/rendering/gpu_gl.cpp — OpenGL 3.3 core-profile backend.
//
// Self-contained: declares exactly the GL entry points it uses and loads
// them at runtime (wglGetProcAddress/GetProcAddress on Windows,
// glXGetProcAddress + libGL.so on X11), so the build needs no GL SDK.
// Present path: SwapBuffers (WGL) / glXSwapBuffers (GLX).
#if !defined(_WIN32)
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include <dlfcn.h>
#endif

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

#include "engine/core/log.h"
#include "engine/rendering/gpu_backend.h"

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <X11/Xlib.h>
#include <X11/Xutil.h>
// GLX types (glx.h is not required at build time; entry points are loaded
// from libGL at runtime like the rest of the GL dispatch).
using GLXContext = struct __GLXcontextRec*;
using GLXFBConfig = struct __GLXFBConfigRec*;
#endif

namespace prism::gpu {
namespace {

// ---------------------------------------------------------------- GL types --
using GLenum = uint32_t;
using GLuint = uint32_t;
using GLint = int32_t;
using GLsizei = int32_t;
using GLboolean = uint8_t;
using GLubyte = unsigned char;
using GLbitfield = uint32_t;
using GLfloat = float;
using GLchar = char;
using GLsizeiptr = ptrdiff_t;
using GLintptr = ptrdiff_t;

constexpr GLenum GL_TRIANGLES = 0x0004;
constexpr GLenum GL_UNSIGNED_SHORT = 0x1403;
constexpr GLenum GL_UNSIGNED_BYTE = 0x1401;
constexpr GLenum GL_FLOAT = 0x1406;
constexpr GLenum GL_TEXTURE_2D = 0x0DE1;
constexpr GLenum GL_TEXTURE0 = 0x84C0;
constexpr GLenum GL_TEXTURE_MIN_FILTER = 0x2801;
constexpr GLenum GL_TEXTURE_MAG_FILTER = 0x2800;
constexpr GLenum GL_LINEAR = 0x2601;
constexpr GLenum GL_TEXTURE_WRAP_S = 0x2802;
constexpr GLenum GL_TEXTURE_WRAP_T = 0x2803;
constexpr GLenum GL_CLAMP_TO_EDGE = 0x812F;
constexpr GLenum GL_RGBA = 0x1908;
constexpr GLenum GL_RGBA8 = 0x8058;
constexpr GLenum GL_UNPACK_ALIGNMENT = 0x0CF5;
constexpr GLenum GL_BLEND = 0x0BE2;
constexpr GLenum GL_SRC_ALPHA = 0x0302;
constexpr GLenum GL_ONE_MINUS_SRC_ALPHA = 0x0303;
constexpr GLenum GL_SCISSOR_TEST = 0x0C11;
constexpr GLbitfield GL_COLOR_BUFFER_BIT = 0x00004000;
constexpr GLenum GL_ARRAY_BUFFER = 0x8892;
constexpr GLenum GL_ELEMENT_ARRAY_BUFFER = 0x8893;
constexpr GLenum GL_STREAM_DRAW = 0x88E0;
constexpr GLenum GL_STATIC_DRAW = 0x88E4;
constexpr GLenum GL_FRAGMENT_SHADER = 0x8B30;
constexpr GLenum GL_VERTEX_SHADER = 0x8B31;
constexpr GLenum GL_COMPILE_STATUS = 0x8B81;
constexpr GLenum GL_LINK_STATUS = 0x8B82;

#if defined(_WIN32)
constexpr int WGL_CONTEXT_MAJOR_VERSION_ARB = 0x2091;
constexpr int WGL_CONTEXT_MINOR_VERSION_ARB = 0x2092;
constexpr int WGL_CONTEXT_PROFILE_MASK_ARB = 0x9126;
constexpr int WGL_CONTEXT_CORE_PROFILE_BIT_ARB = 0x00000001;
#else
constexpr int GLX_CONTEXT_MAJOR_VERSION_ARB = 0x2091;
constexpr int GLX_CONTEXT_MINOR_VERSION_ARB = 0x2092;
constexpr int GLX_CONTEXT_PROFILE_MASK_ARB = 0x9126;
constexpr int GLX_CONTEXT_CORE_PROFILE_BIT_ARB = 0x00000001;
#endif

// -------------------------------------------------------------- loader -----
struct GL {
    // 1.1 entry points come from the GL library itself.
    void (*Clear)(GLbitfield) = nullptr;
    void (*ClearColor)(GLfloat, GLfloat, GLfloat, GLfloat) = nullptr;
    void (*Enable)(GLenum) = nullptr;
    void (*Disable)(GLenum) = nullptr;
    void (*BlendFunc)(GLenum, GLenum) = nullptr;
    void (*Viewport)(GLint, GLint, GLsizei, GLsizei) = nullptr;
    void (*Scissor)(GLint, GLint, GLsizei, GLsizei) = nullptr;
    void (*PixelStorei)(GLenum, GLint) = nullptr;
    void (*GenTextures)(GLsizei, GLuint*) = nullptr;
    void (*DeleteTextures)(GLsizei, const GLuint*) = nullptr;
    void (*BindTexture)(GLenum, GLuint) = nullptr;
    void (*TexParameteri)(GLenum, GLenum, GLint) = nullptr;
    void (*TexImage2D)(GLenum, GLint, GLint, GLsizei, GLsizei, GLint, GLenum, GLenum,
                       const void*) = nullptr;
    void (*DrawElements)(GLenum, GLsizei, GLenum, const void*) = nullptr;

    // 1.2+/2.0 entry points.
    void (*ActiveTexture)(GLenum) = nullptr;
    void (*GenBuffers)(GLsizei, GLuint*) = nullptr;
    void (*DeleteBuffers)(GLsizei, const GLuint*) = nullptr;
    void (*BindBuffer)(GLenum, GLuint) = nullptr;
    void (*BufferData)(GLenum, GLsizeiptr, const void*, GLenum) = nullptr;
    void (*BufferSubData)(GLenum, GLintptr, GLsizeiptr, const void*) = nullptr;
    void (*GenVertexArrays)(GLsizei, GLuint*) = nullptr;
    void (*DeleteVertexArrays)(GLsizei, const GLuint*) = nullptr;
    void (*BindVertexArray)(GLuint) = nullptr;
    void (*EnableVertexAttribArray)(GLuint) = nullptr;
    void (*VertexAttribPointer)(GLuint, GLint, GLenum, GLboolean, GLsizei, const void*) = nullptr;
    GLuint (*CreateShader)(GLenum) = nullptr;
    void (*ShaderSource)(GLuint, GLsizei, const GLchar* const*, const GLint*) = nullptr;
    void (*CompileShader)(GLuint) = nullptr;
    void (*GetShaderiv)(GLuint, GLenum, GLint*) = nullptr;
    void (*DeleteShader)(GLuint) = nullptr;
    GLuint (*CreateProgram)() = nullptr;
    void (*AttachShader)(GLuint, GLuint) = nullptr;
    void (*LinkProgram)(GLuint) = nullptr;
    void (*GetProgramiv)(GLuint, GLenum, GLint*) = nullptr;
    void (*DeleteProgram)(GLuint) = nullptr;
    void (*UseProgram)(GLuint) = nullptr;
    void (*Uniform4f)(GLint, float, float, float, float) = nullptr;
    GLint (*GetUniformLocation)(GLuint, const GLchar*) = nullptr;
    void (*Uniform1i)(GLint, GLint) = nullptr;
    void (*Uniform2f)(GLint, GLfloat, GLfloat) = nullptr;
};

#if defined(_WIN32)
using ProcFn = PROC(WINAPI*)(LPCSTR);
HMODULE g_opengl32 = nullptr;
HGLRC(WINAPI* wglCreateContextAttribsARB)(HDC, HGLRC, const int*) = nullptr;

void* load_proc(const char* name) {
    void* p = nullptr;
    if (wglCreateContextAttribsARB || true) {
        p = reinterpret_cast<void*>(wglGetProcAddress(name));
        if (p == nullptr || p == (void*)0x1 || p == (void*)0x2 || p == (void*)0x3 ||
            p == (void*)-1) {
            p = nullptr;
        }
    }
    if (!p && g_opengl32) {
        p = reinterpret_cast<void*>(GetProcAddress(g_opengl32, name));
    }
    return p;
}
#else
using ProcFn = void* (*)(const char*);
void* g_libgl = nullptr;
void* g_libx11 = nullptr;
using GlXGetProcAddressFn = void* (*)(const GLubyte*);
GlXGetProcAddressFn glXGetProcAddress_ = nullptr;
// libGL entry points used outside the loader.
Bool (*glXMakeCurrent_)(Display*, ::Window, GLXContext) = nullptr;
void (*glXSwapBuffers_)(Display*, ::Window) = nullptr;
void (*glXDestroyContext_)(Display*, GLXContext) = nullptr;
// libX11 entry points (the project loads X11 dynamically).
int (*XGetWindowAttributes_)(Display*, ::Window, XWindowAttributes*) = nullptr;
int (*XFree_)(void*) = nullptr;
XID (*XVisualIDFromVisual_)(Visual*) = nullptr;

void* load_proc(const char* name) {
    void* p = nullptr;
    if (glXGetProcAddress_) {
        p = glXGetProcAddress_(reinterpret_cast<const GLubyte*>(name));
    }
    if (!p && g_libgl) {
        p = dlsym(g_libgl, name);
    }
    return p;
}
#endif

template <typename T>
bool load_fn(T& fn, const char* name) {
    fn = reinterpret_cast<T>(load_proc(name));
    return fn != nullptr;
}

bool load_gl(GL& gl) {
    bool ok = true;
    ok &= load_fn(gl.Clear, "glClear");
    ok &= load_fn(gl.ClearColor, "glClearColor");
    ok &= load_fn(gl.Enable, "glEnable");
    ok &= load_fn(gl.Disable, "glDisable");
    ok &= load_fn(gl.BlendFunc, "glBlendFunc");
    ok &= load_fn(gl.Viewport, "glViewport");
    ok &= load_fn(gl.Scissor, "glScissor");
    ok &= load_fn(gl.PixelStorei, "glPixelStorei");
    ok &= load_fn(gl.GenTextures, "glGenTextures");
    ok &= load_fn(gl.DeleteTextures, "glDeleteTextures");
    ok &= load_fn(gl.BindTexture, "glBindTexture");
    ok &= load_fn(gl.TexParameteri, "glTexParameteri");
    ok &= load_fn(gl.TexImage2D, "glTexImage2D");
    ok &= load_fn(gl.DrawElements, "glDrawElements");
    ok &= load_fn(gl.ActiveTexture, "glActiveTexture");
    ok &= load_fn(gl.GenBuffers, "glGenBuffers");
    ok &= load_fn(gl.DeleteBuffers, "glDeleteBuffers");
    ok &= load_fn(gl.BindBuffer, "glBindBuffer");
    ok &= load_fn(gl.BufferData, "glBufferData");
    ok &= load_fn(gl.BufferSubData, "glBufferSubData");
    ok &= load_fn(gl.GenVertexArrays, "glGenVertexArrays");
    ok &= load_fn(gl.DeleteVertexArrays, "glDeleteVertexArrays");
    ok &= load_fn(gl.BindVertexArray, "glBindVertexArray");
    ok &= load_fn(gl.EnableVertexAttribArray, "glEnableVertexAttribArray");
    ok &= load_fn(gl.VertexAttribPointer, "glVertexAttribPointer");
    ok &= load_fn(gl.CreateShader, "glCreateShader");
    ok &= load_fn(gl.ShaderSource, "glShaderSource");
    ok &= load_fn(gl.CompileShader, "glCompileShader");
    ok &= load_fn(gl.GetShaderiv, "glGetShaderiv");
    ok &= load_fn(gl.DeleteShader, "glDeleteShader");
    ok &= load_fn(gl.CreateProgram, "glCreateProgram");
    ok &= load_fn(gl.AttachShader, "glAttachShader");
    ok &= load_fn(gl.LinkProgram, "glLinkProgram");
    ok &= load_fn(gl.GetProgramiv, "glGetProgramiv");
    ok &= load_fn(gl.DeleteProgram, "glDeleteProgram");
    ok &= load_fn(gl.UseProgram, "glUseProgram");
    ok &= load_fn(gl.Uniform4f, "glUniform4f");
    ok &= load_fn(gl.GetUniformLocation, "glGetUniformLocation");
    ok &= load_fn(gl.Uniform1i, "glUniform1i");
    ok &= load_fn(gl.Uniform2f, "glUniform2f");
    return ok;
}

// ------------------------------------------------------------- shaders -----
const char* kVertSrc = R"(#version 330 core
layout(location = 0) in vec2 a_pos;
layout(location = 1) in vec2 a_uv;
layout(location = 2) in vec4 a_color;
out vec2 v_uv;
out vec4 v_color;
uniform vec2 u_scale;
uniform vec2 u_translate;
void main() {
    v_uv = a_uv;
    // Vertex colors are packed 0xRRGGBBAA (Color::to_u32); the raw byte
    // attribute yields (a,b,g,r) on little-endian, so swizzle back here.
    v_color = a_color.wzyx;
    gl_Position = vec4(a_pos * u_scale + u_translate, 0.0, 1.0);
})";

const char* kFragSrc = R"(#version 330 core
in vec2 v_uv;
in vec4 v_color;
out vec4 o_color;
uniform sampler2D u_tex;
uniform vec4 u_effect;     // x: id, y: strength, z: time, w: unused
uniform vec2 u_resolution; // framebuffer pixels
// PRISM_CUSTOM_EFFECT_BEGIN
// Screen-space post effect.  Replace this region with a custom
// `vec4 prism_effect(vec4 color, vec2 screen_pos)` to author your own look.
vec4 prism_effect(vec4 color, vec2 screen_pos) {
    float id = u_effect.x;
    float strength = u_effect.y;
    if (id == 1.0 || id == 4.0) { // scanlines
        float s = 0.88 + 0.12 * sin(screen_pos.y * 3.14159);
        color.rgb *= mix(1.0, s, strength);
    }
    if (id == 2.0 || id == 4.0) { // vignette
        float d = distance(screen_pos / u_resolution, vec2(0.5));
        color.rgb *= mix(1.0, smoothstep(0.9, 0.35, d), strength);
    }
    if (id == 3.0 || id == 4.0) { // noise
        float n = fract(sin(dot(screen_pos + u_effect.z * 61.0,
                                vec2(12.9898, 78.233))) * 43758.5453);
        color.rgb += (n - 0.5) * 0.22 * strength;
    }
    return color;
}
// PRISM_CUSTOM_EFFECT_END
void main() {
    o_color = prism_effect(v_color * texture(u_tex, v_uv), gl_FragCoord.xy);
})";

// Builds the fragment source, substituting a user effect (custom != null)
// for the region between the PRISM_CUSTOM_EFFECT markers.
std::string build_frag_source(const char* custom) {
    static const char kBegin[] = "// PRISM_CUSTOM_EFFECT_BEGIN";
    static const char kEnd[] = "// PRISM_CUSTOM_EFFECT_END";
    std::string src = kFragSrc;
    if (!custom || !*custom) {
        return src;
    }
    const size_t b = src.find(kBegin);
    const size_t e = src.find(kEnd);
    if (b == std::string::npos || e == std::string::npos || e < b) {
        return src;
    }
    std::string replacement = std::string(kBegin) + "\n" + custom + "\n";
    return src.substr(0, b) + replacement + src.substr(e);
}

GLuint compile_shader(GL& gl, GLenum type, const char* src) {
    const GLuint shader = gl.CreateShader(type);
    gl.ShaderSource(shader, 1, &src, nullptr);
    gl.CompileShader(shader);
    GLint status = 0;
    gl.GetShaderiv(shader, GL_COMPILE_STATUS, &status);
    if (!status) {
        PRISM_LOG_ERROR("gl: shader compilation failed");
        gl.DeleteShader(shader);
        return 0;
    }
    return shader;
}

// ------------------------------------------------------------ device -------
class GLDevice final : public Device {
public:
    ~GLDevice() override {
        if (program_) gl_.DeleteProgram(program_);
        if (vao_) gl_.DeleteVertexArrays(1, &vao_);
        if (vbo_) gl_.DeleteBuffers(1, &vbo_);
        if (ibo_) gl_.DeleteBuffers(1, &ibo_);
        if (white_) gl_.DeleteTextures(1, &white_);
        if (atlas_) gl_.DeleteTextures(1, &atlas_);
#if defined(_WIN32)
        if (context_) {
            wglMakeCurrent(dc_, nullptr);
            wglDeleteContext(context_);
        }
        if (hwnd_ && dc_) {
            ReleaseDC(hwnd_, dc_);
        }
#else
        if (context_ && display_ && glXMakeCurrent_) {
            glXMakeCurrent_(display_, 0, nullptr);
            if (glXDestroyContext_) {
                glXDestroyContext_(display_, context_);
            }
        }
#endif
    }

    const char* name() const override { return "opengl"; }

    bool resize(int width, int height) override {
        width_ = width > 0 ? width : 1;
        height_ = height > 0 ? height : 1;
        return true;
    }

    bool render(const r::DrawList& list, const AtlasTexture& atlas, float scale,
                Color clear) override {
        if (!program_ || width_ <= 0 || height_ <= 0) {
            return false;
        }
        // Custom effect hook: rebuild the pipeline when the source changes.
        const std::string want = list.custom_shader ? list.custom_shader : "";
        if (want != custom_frag_ && want != failed_frag_) {
            if (!init_program(want.empty() ? nullptr : want.c_str())) {
                PRISM_LOG_ERROR("gl: pipeline rebuild failed; keeping current");
            }
        }
        if (!program_) {
            return false;
        }
        gl_.Viewport(0, 0, width_, height_);
        gl_.ClearColor(clear.r, clear.g, clear.b, 1.0f);
        gl_.Clear(GL_COLOR_BUFFER_BIT);
        gl_.Enable(GL_BLEND);
        gl_.BlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        gl_.Enable(GL_SCISSOR_TEST);
        gl_.UseProgram(program_);
        gl_.Uniform2f(u_scale_, 2.0f * scale / float(width_),
                      -2.0f * scale / float(height_));
        gl_.Uniform2f(u_translate_, -1.0f, 1.0f);
        if (u_effect_ >= 0) {
            gl_.Uniform4f(u_effect_, float(list.post_effect_id),
                          list.post_effect_strength, list.post_effect_time, 0.0f);
        }
        if (u_resolution_ >= 0) {
            gl_.Uniform2f(u_resolution_, float(width_), float(height_));
        }

        // Font atlas texture (uploaded when it changes).
        gl_.ActiveTexture(GL_TEXTURE0);
        if (atlas.rgba && atlas.width > 0 && atlas.height > 0) {
            if (atlas_ == 0) {
                gl_.GenTextures(1, &atlas_);
            }
            if (atlas_w_ != atlas.width || atlas_h_ != atlas.height ||
                atlas_ptr_ != atlas.rgba) {
                gl_.BindTexture(GL_TEXTURE_2D, atlas_);
                gl_.PixelStorei(GL_UNPACK_ALIGNMENT, 1);
                gl_.TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, atlas.width, atlas.height, 0,
                               GL_RGBA, GL_UNSIGNED_BYTE, atlas.rgba);
                gl_.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
                gl_.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
                gl_.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
                gl_.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
                atlas_w_ = atlas.width;
                atlas_h_ = atlas.height;
                atlas_ptr_ = atlas.rgba;
            }
        }
        gl_.Uniform1i(u_tex_, 0);

        // Stream vertex data with explicit orphaning: re-specify the buffer
        // (discards in-flight contents, no GPU sync), then sub-upload.
        gl_.BindVertexArray(vao_);
        const GLsizeiptr vbytes =
            GLsizeiptr(list.vertices.size() * sizeof(r::Vertex));
        const GLsizeiptr ibytes = GLsizeiptr(list.indices.size() * sizeof(uint16_t));
        gl_.BindBuffer(GL_ARRAY_BUFFER, vbo_);
        if (vbytes > vbo_cap_) {
            vbo_cap_ = vbytes + vbo_cap_ / 2; // 1.5x growth
            gl_.BufferData(GL_ARRAY_BUFFER, vbo_cap_, nullptr, GL_STREAM_DRAW);
        }
        gl_.BufferData(GL_ARRAY_BUFFER, vbytes, nullptr, GL_STREAM_DRAW);
        gl_.BufferSubData(GL_ARRAY_BUFFER, 0, vbytes, list.vertices.data());
        gl_.BindBuffer(GL_ELEMENT_ARRAY_BUFFER, ibo_);
        if (ibytes > ibo_cap_) {
            ibo_cap_ = ibytes + ibo_cap_ / 2;
            gl_.BufferData(GL_ELEMENT_ARRAY_BUFFER, ibo_cap_, nullptr, GL_STREAM_DRAW);
        }
        gl_.BufferData(GL_ELEMENT_ARRAY_BUFFER, ibytes, nullptr, GL_STREAM_DRAW);
        gl_.BufferSubData(GL_ELEMENT_ARRAY_BUFFER, 0, ibytes, list.indices.data());

        // State cache: redundant texture binds and scissor changes are common
        // in dense UIs (adjacent batches share state).
        GLuint bound_tex = 0;
        int last_sx = -1, last_sy = -1, last_sw = -1, last_sh = -1;
        for (const r::DrawCmd& cmd : list.commands) {
            if (cmd.index_count == 0) {
                continue;
            }
            const float x = cmd.clip_rect.x * scale;
            const float y = cmd.clip_rect.y * scale;
            const float w = cmd.clip_rect.width * scale;
            const float h = cmd.clip_rect.height * scale;
            // GL scissor origin is bottom-left.
            const int sx = int(x);
            const int sy = int(float(height_) - y - h);
            const int sw = int(w);
            const int sh = int(h);
            if (sx != last_sx || sy != last_sy || sw != last_sw || sh != last_sh) {
                gl_.Scissor(sx, sy, sw, sh);
                last_sx = sx;
                last_sy = sy;
                last_sw = sw;
                last_sh = sh;
            }
            const GLuint tex =
                cmd.texture_id == r::kTextureIdFontAtlas && atlas_ ? atlas_ : white_;
            if (tex != bound_tex) {
                gl_.BindTexture(GL_TEXTURE_2D, tex);
                bound_tex = tex;
            }
            gl_.DrawElements(GL_TRIANGLES, GLsizei(cmd.index_count), GL_UNSIGNED_SHORT,
                             reinterpret_cast<const void*>(
                                 size_t(cmd.index_offset) * sizeof(uint16_t)));
        }
        gl_.Disable(GL_SCISSOR_TEST);
        gl_.BindVertexArray(0);
        return true;
    }

    bool present() override {
#if defined(_WIN32)
        return SwapBuffers(dc_) != 0;
#else
        if (glXSwapBuffers_) {
            glXSwapBuffers_(display_, xwindow_);
        }
        return true;
#endif
    }

    // --- initialization helpers ---
    GL gl_{};
    int width_ = 1, height_ = 1;
    GLuint program_ = 0, vao_ = 0, vbo_ = 0, ibo_ = 0, white_ = 0, atlas_ = 0;
    GLint u_scale_ = -1, u_translate_ = -1, u_tex_ = -1;
    GLint u_effect_ = -1, u_resolution_ = -1;
    std::string custom_frag_; // current custom effect source ("" = builtin)
    std::string failed_frag_; // known-bad source: compile once, then skip
    int atlas_w_ = 0, atlas_h_ = 0;
    const uint8_t* atlas_ptr_ = nullptr;
    GLsizeiptr vbo_cap_ = 0, ibo_cap_ = 0;
#if defined(_WIN32)
    HWND hwnd_ = nullptr;
    HDC dc_ = nullptr;
    HGLRC context_ = nullptr;
#else
    Display* display_ = nullptr;
    ::Window xwindow_ = 0;
    GLXContext context_ = nullptr;
#endif

    bool init_program(const char* custom = nullptr) {
        if (build_program(custom)) {
            custom_frag_ = custom ? custom : "";
            failed_frag_.clear();
            return true;
        }
        if (custom && *custom) {
            // A broken custom effect must never take the app down.
            PRISM_LOG_ERROR("gl: custom effect failed to compile; "
                            "using the built-in shader");
            failed_frag_ = custom;
            if (build_program(nullptr)) {
                custom_frag_.clear();
                return true;
            }
        }
        return false;
    }

    bool build_program(const char* custom = nullptr) {
        const std::string frag = build_frag_source(custom);
        const GLuint vs = compile_shader(gl_, GL_VERTEX_SHADER, kVertSrc);
        const GLuint fs = compile_shader(gl_, GL_FRAGMENT_SHADER, frag.c_str());
        if (!vs || !fs) {
            gl_.DeleteShader(vs);
            gl_.DeleteShader(fs);
            return false;
        }
        if (program_) {
            gl_.DeleteProgram(program_); // commit new program only on success
            program_ = 0;
        }
        program_ = gl_.CreateProgram();
        gl_.AttachShader(program_, vs);
        gl_.AttachShader(program_, fs);
        gl_.LinkProgram(program_);
        GLint status = 0;
        gl_.GetProgramiv(program_, GL_LINK_STATUS, &status);
        gl_.DeleteShader(vs);
        gl_.DeleteShader(fs);
        if (!status) {
            PRISM_LOG_ERROR("gl: program link failed");
            return false;
        }
        u_scale_ = gl_.GetUniformLocation(program_, "u_scale");
        u_translate_ = gl_.GetUniformLocation(program_, "u_translate");
        u_tex_ = gl_.GetUniformLocation(program_, "u_tex");
        u_effect_ = gl_.GetUniformLocation(program_, "u_effect");
        u_resolution_ = gl_.GetUniformLocation(program_, "u_resolution");

        if (!vao_) {
            gl_.GenVertexArrays(1, &vao_);
            gl_.GenBuffers(1, &vbo_);
            gl_.GenBuffers(1, &ibo_);
        }
        gl_.BindVertexArray(vao_);
        gl_.BindBuffer(GL_ARRAY_BUFFER, vbo_);
        gl_.EnableVertexAttribArray(0);
        gl_.VertexAttribPointer(0, 2, GL_FLOAT, 0, sizeof(r::Vertex),
                                reinterpret_cast<const void*>(0));
        gl_.EnableVertexAttribArray(1);
        gl_.VertexAttribPointer(1, 2, GL_FLOAT, 0, sizeof(r::Vertex),
                                reinterpret_cast<const void*>(sizeof(float) * 2));
        gl_.EnableVertexAttribArray(2);
        // Color::to_u32() is 0xRRGGBBAA; the raw byte read yields
        // (a,b,g,r) on little-endian.  The shared vertex shader swizzles
        // back with a_color.wzyx — keep in sync with shaders/prism.vert.
        gl_.VertexAttribPointer(2, 4, GL_UNSIGNED_BYTE, 1, sizeof(r::Vertex),
                                reinterpret_cast<const void*>(sizeof(float) * 4));
        gl_.BindVertexArray(0);

        // Solid-white texture for untextured geometry (slot 0 semantics).
        gl_.GenTextures(1, &white_);
        gl_.BindTexture(GL_TEXTURE_2D, white_);
        const uint8_t px[4] = {255, 255, 255, 255};
        gl_.TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, px);
        gl_.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        gl_.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        return true;
    }
};

#if defined(_WIN32)
// ------------------------------------------------------------- WGL ---------
using WglCreateContextAttribsARB_t = HGLRC(WINAPI*)(HDC, HGLRC, const int*);

std::unique_ptr<Device> create_wgl(void* hwnd_ptr, int width, int height) {
    HWND hwnd = static_cast<HWND>(hwnd_ptr);
    if (!hwnd) {
        return nullptr;
    }
    if (!g_opengl32) {
        g_opengl32 = LoadLibraryA("opengl32.dll");
    }
    if (!g_opengl32) {
        return nullptr;
    }
    HDC dc = GetDC(hwnd);

    // Pixel format for the real context.
    PIXELFORMATDESCRIPTOR pfd{};
    pfd.nSize = sizeof(pfd);
    pfd.nVersion = 1;
    pfd.dwFlags = PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER;
    pfd.iPixelType = PFD_TYPE_RGBA;
    pfd.cColorBits = 32;
    pfd.cAlphaBits = 8;
    pfd.cDepthBits = 0;
    pfd.cStencilBits = 0;
    pfd.iLayerType = PFD_MAIN_PLANE;
    const int pf = ChoosePixelFormat(dc, &pfd);
    if (!pf || !SetPixelFormat(dc, pf, &pfd)) {
        ReleaseDC(hwnd, dc);
        return nullptr;
    }

    // Dummy context to bootstrap wglCreateContextAttribsARB.
    HGLRC dummy = wglCreateContext(dc);
    if (!dummy) {
        ReleaseDC(hwnd, dc);
        return nullptr;
    }
    wglMakeCurrent(dc, dummy);
    wglCreateContextAttribsARB = reinterpret_cast<WglCreateContextAttribsARB_t>(
        wglGetProcAddress("wglCreateContextAttribsARB"));

    HGLRC context = nullptr;
    if (wglCreateContextAttribsARB) {
        const int attribs[] = {WGL_CONTEXT_MAJOR_VERSION_ARB,
                               3,
                               WGL_CONTEXT_MINOR_VERSION_ARB,
                               3,
                               WGL_CONTEXT_PROFILE_MASK_ARB,
                               WGL_CONTEXT_CORE_PROFILE_BIT_ARB,
                               0};
        context = wglCreateContextAttribsARB(dc, nullptr, attribs);
    } else {
        context = dummy; // fall back to the legacy context
    }
    if (context != dummy) {
        wglMakeCurrent(dc, nullptr);
        wglDeleteContext(dummy);
    }
    if (!context || !wglMakeCurrent(dc, context)) {
        if (context) {
            wglDeleteContext(context);
        }
        ReleaseDC(hwnd, dc);
        return nullptr;
    }

    auto dev = std::make_unique<GLDevice>();
    dev->hwnd_ = hwnd;
    dev->dc_ = dc;
    dev->context_ = context;
    if (!load_gl(dev->gl_) || !dev->init_program()) {
        return nullptr; // destructor cleans up
    }
    dev->resize(width, height);
    PRISM_LOG_INFO("gl: OpenGL 3.3 context created (WGL)");
    return dev;
}
#else
// ------------------------------------------------------------- GLX ---------
using GlXCreateContextAttribsARB_t = GLXContext(*)(Display*, GLXFBConfig, GLXContext, Bool,
                                                   const int*);

std::unique_ptr<Device> create_glx(void* display_ptr, void* window_ptr, int width,
                                   int height) {
    Display* display = static_cast<Display*>(display_ptr);
    const ::Window window = reinterpret_cast<::Window>(window_ptr);
    if (!display || !window) {
        return nullptr;
    }
    if (!g_libgl) {
        g_libgl = dlopen("libGL.so.1", RTLD_LAZY | RTLD_GLOBAL);
        if (!g_libgl) {
            g_libgl = dlopen("libGL.so", RTLD_LAZY | RTLD_GLOBAL);
        }
        if (g_libgl) {
            glXGetProcAddress_ =
                reinterpret_cast<GlXGetProcAddressFn>(dlsym(g_libgl, "glXGetProcAddress"));
        }
    }
    if (!g_libx11) {
        g_libx11 = dlopen("libX11.so.6", RTLD_LAZY | RTLD_GLOBAL);
        if (g_libx11) {
            XGetWindowAttributes_ = reinterpret_cast<int (*)(Display*, ::Window,
                                                             XWindowAttributes*)>(
                dlsym(g_libx11, "XGetWindowAttributes"));
            XFree_ = reinterpret_cast<int (*)(void*)>(dlsym(g_libx11, "XFree"));
            XVisualIDFromVisual_ =
                reinterpret_cast<XID (*)(Visual*)>(dlsym(g_libx11, "XVisualIDFromVisual"));
        }
    }
    if (!g_libgl || !glXGetProcAddress_ || !XGetWindowAttributes_ || !XFree_ ||
        !XVisualIDFromVisual_) {
        return nullptr;
    }
    glXMakeCurrent_ =
        reinterpret_cast<Bool (*)(Display*, ::Window, GLXContext)>(load_proc("glXMakeCurrent"));
    glXSwapBuffers_ =
        reinterpret_cast<void (*)(Display*, ::Window)>(load_proc("glXSwapBuffers"));
    glXDestroyContext_ =
        reinterpret_cast<void (*)(Display*, GLXContext)>(load_proc("glXDestroyContext"));
    if (!glXMakeCurrent_ || !glXSwapBuffers_ || !glXDestroyContext_) {
        return nullptr;
    }

    // Pick an FBConfig matching the window's visual.
    int screen = DefaultScreen(display);
    const int fb_attribs[] = {0x8001 /*GLX_X_VISUAL_TYPE*/,
                              0x8002 /*GLX_TRUE_COLOR*/, 0x8010 /*GLX_DRAWABLE_TYPE*/,
                              0x00000004 /*GLX_WINDOW_BIT*/, 0x8011 /*GLX_RENDER_TYPE*/,
                              0x00000008 /*GLX_RGBA_BIT*/, 0x8014 /*GLX_DOUBLEBUFFER*/, 1,
                              0};
    auto glXChooseFBConfig = reinterpret_cast<GLXFBConfig* (*)(Display*, int, const int*,
                                                               int*)>(
        load_proc("glXChooseFBConfig"));
    auto glXGetVisualFromFBConfig =
        reinterpret_cast<XVisualInfo* (*)(Display*, GLXFBConfig)>(
            load_proc("glXGetVisualFromFBConfig"));
    auto glXCreateContextAttribs =
        reinterpret_cast<GlXCreateContextAttribsARB_t>(
            load_proc("glXCreateContextAttribsARB"));
    if (!glXChooseFBConfig || !glXGetVisualFromFBConfig || !glXCreateContextAttribs) {
        return nullptr;
    }
    int n = 0;
    GLXFBConfig* configs = glXChooseFBConfig(display, screen, fb_attribs, &n);
    if (!configs || n == 0) {
        return nullptr;
    }
    XWindowAttributes attrs{};
    XGetWindowAttributes_(display, window, &attrs);
    GLXFBConfig chosen = configs[0];
    for (int i = 0; i < n; ++i) {
        XVisualInfo* vi = glXGetVisualFromFBConfig(display, configs[i]);
        if (vi) {
            if (vi->visualid == XVisualIDFromVisual_(attrs.visual)) {
                chosen = configs[i];
            }
            XFree_(vi);
        }
    }
    XFree_(configs);

    const int attribs[] = {GLX_CONTEXT_MAJOR_VERSION_ARB, 3, GLX_CONTEXT_MINOR_VERSION_ARB,
                           3, GLX_CONTEXT_PROFILE_MASK_ARB,
                           GLX_CONTEXT_CORE_PROFILE_BIT_ARB, 0};
    GLXContext context = glXCreateContextAttribs(display, chosen, nullptr, True, attribs);
    if (!context) {
        return nullptr;
    }
    if (!glXMakeCurrent_(display, window, context)) {
        glXDestroyContext_(display, context);
        return nullptr;
    }

    auto dev = std::make_unique<GLDevice>();
    dev->display_ = display;
    dev->xwindow_ = window;
    dev->context_ = context;
    if (!load_gl(dev->gl_) || !dev->init_program()) {
        return nullptr;
    }
    dev->resize(width, height);
    PRISM_LOG_INFO("gl: OpenGL 3.3 context created (GLX)");
    return dev;
}
#endif

} // namespace

std::unique_ptr<Device> create_device_gl(void* native_display, void* native_window,
                                         int width, int height) {
#if defined(_WIN32)
    (void)native_display;
    return create_wgl(native_window, width, height);
#else
    return create_glx(native_display, native_window, width, height);
#endif
}

} // namespace prism::gpu
