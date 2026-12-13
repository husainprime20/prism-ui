// engine/rendering/gpu_dx11.cpp — Direct3D 11 renderer (Windows).
//
// The D3D11 backend for Windows: the primary gaming API on the platform.
// Mirrors gpu_gl.cpp: one dynamic vertex/index pair streamed with
// Map(WRITE_DISCARD), one pipeline (compiled from embedded HLSL), scissor
// per draw batch, atlas + white SRVs, alpha blending.
//
// Vertex colors are packed 0xRRGGBBAA (Color::to_u32); the DXGI byte read
// yields (a,b,g,r), so the vertex shader swizzles back — keep in sync with
// shaders/prism.vert and gpu_gl.cpp's kVertSrc.
//
// Custom effects: set a custom shader source through the draw list
// (`custom_shader`, HLSL defining `float4 prism_effect(float4, float2)`).
// The effect region is marked PRISM_CUSTOM_EFFECT_BEGIN/END below.

#if defined(_WIN32)

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <d3d11.h>
#include <d3dcompiler.h>
#include <dxgi.h>

#include <cstring>
#include <memory>
#include <string>

#include "engine/core/log.h"
#include "engine/core/types.h"
#include "engine/rendering/draw_list.h"
#include "engine/rendering/gpu_backend.h"

#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "dxgi.lib")
#pragma comment(lib, "d3dcompiler.lib")

namespace prism::gpu {
namespace {

const char* kHlsl = R"(
cbuffer Params : register(b0) {
    float2 u_scale;
    float2 u_translate;
    float4 u_effect;     // x: id, y: strength, z: time
    float4 u_resolution; // w, h
};

struct VSIn {
    float2 pos : POS;
    float2 uv  : TEX;
    float4 col : COL;
};
struct VSOut {
    float4 pos  : SV_POSITION;
    float2 uv   : TEX;
    float4 col  : COL;
};

VSOut vs_main(VSIn i) {
    VSOut o;
    o.pos = float4(i.pos * u_scale + u_translate, 0.0, 1.0);
    o.uv = i.uv;
    // Packed 0xRRGGBBAA bytes arrive as (a,b,g,r); swizzle back.
    o.col = i.col.wzyx;
    return o;
}

Texture2D u_tex : register(t0);
SamplerState u_samp : register(s0);

// PRISM_CUSTOM_EFFECT_BEGIN
// Screen-space post effect (keep in sync with prism.frag and gpu_gl.cpp).
float4 prism_effect(float4 color, float2 screen_pos) {
    float id = u_effect.x;
    float strength = u_effect.y;
    if (id == 1.0 || id == 4.0) { // scanlines
        float s = 0.88 + 0.12 * sin(screen_pos.y * 3.14159);
        color.rgb *= lerp(1.0, s, strength);
    }
    if (id == 2.0 || id == 4.0) { // vignette
        float d = distance(screen_pos / u_resolution.xy, float2(0.5, 0.5));
        color.rgb *= lerp(1.0, smoothstep(0.9, 0.35, d), strength);
    }
    if (id == 3.0 || id == 4.0) { // noise
        float n = frac(sin(dot(screen_pos + u_effect.z * 61.0,
                               float2(12.9898, 78.233))) * 43758.5453);
        color.rgb += (n - 0.5) * 0.22 * strength;
    }
    return color;
}
// PRISM_CUSTOM_EFFECT_END

float4 ps_main(VSOut i) : SV_TARGET {
    return prism_effect(i.col * u_tex.Sample(u_samp, i.uv), i.pos.xy);
}
)";

std::string build_hlsl(const char* custom) {
    static const char kBegin[] = "// PRISM_CUSTOM_EFFECT_BEGIN";
    static const char kEnd[] = "// PRISM_CUSTOM_EFFECT_END";
    std::string src = kHlsl;
    if (!custom || !*custom) {
        return src;
    }
    const size_t b = src.find(kBegin);
    const size_t e = src.find(kEnd);
    if (b == std::string::npos || e == std::string::npos || e < b) {
        return src;
    }
    return src.substr(0, b) + std::string(kBegin) + "\n" + custom + "\n" +
           src.substr(e);
}

struct Params {
    float scale[2];
    float translate[2];
    float effect[4];
    float resolution[4];
};

class Dx11Device final : public Device {
public:
    ~Dx11Device() override { close(); }

    bool initialize(void* hwnd, int width, int height) {
        hwnd_ = static_cast<HWND>(hwnd);
        width_ = width > 0 ? width : 1;
        height_ = height > 0 ? height : 1;

        DXGI_SWAP_CHAIN_DESC sd{};
        sd.BufferCount = 2;
        sd.BufferDesc.Width = UINT(width_);
        sd.BufferDesc.Height = UINT(height_);
        sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        sd.OutputWindow = hwnd_;
        sd.SampleDesc.Count = 1;
        sd.Windowed = TRUE;
        sd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;

        UINT flags = 0;
#if defined(_DEBUG)
        flags |= D3D11_CREATE_DEVICE_DEBUG;
#endif
        D3D_FEATURE_LEVEL level = D3D_FEATURE_LEVEL_11_0;
        HRESULT hr = D3D11CreateDeviceAndSwapChain(
            nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, flags, &level, 1,
            D3D11_SDK_VERSION, &sd, &swap_, &dev_, nullptr, &ctx_);
        if (FAILED(hr)) {
            // WARP: software rasterizer (works everywhere, incl. RDP).
            hr = D3D11CreateDeviceAndSwapChain(
                nullptr, D3D_DRIVER_TYPE_WARP, nullptr, flags, &level, 1,
                D3D11_SDK_VERSION, &sd, &swap_, &dev_, nullptr, &ctx_);
        }
        if (FAILED(hr)) {
            PRISM_LOG_ERROR("dx11: device creation failed (hr=0x%lx)",
                            static_cast<unsigned long>(hr));
            return false;
        }
        if (!create_backbuffer()) {
            return false;
        }
        if (!create_pipeline(nullptr)) {
            return false;
        }
        if (!create_states()) {
            return false;
        }
        if (!create_white()) {
            return false;
        }
        if (!create_buffers()) {
            return false;
        }
        PRISM_LOG_INFO("dx11: ready (%dx%d)", width_, height_);
        return true;
    }

    const char* name() const override { return "directx11"; }

    bool resize(int width, int height) override {
        width_ = width > 0 ? width : 1;
        height_ = height > 0 ? height : 1;
        if (!swap_) {
            return false;
        }
        if (rtv_) {
            rtv_->Release();
            rtv_ = nullptr;
        }
        ctx_->OMSetRenderTargets(0, nullptr, nullptr);
        const HRESULT hr = swap_->ResizeBuffers(0, UINT(width_), UINT(height_),
                                                DXGI_FORMAT_UNKNOWN, 0);
        if (FAILED(hr)) {
            return false;
        }
        return create_backbuffer();
    }

    bool render(const r::DrawList& list, const AtlasTexture& atlas, float scale,
                Color clear) override {
        if (!swap_ || !ctx_) {
            return false;
        }
        // Custom effect hook: rebuild the pipeline when the source changes.
        // Known-bad sources are skipped; a rebuild failure keeps rendering
        // with the current pipeline instead of failing the frame.
        const std::string want = list.custom_shader ? list.custom_shader : "";
        if (want != custom_src_ && want != failed_custom_) {
            if (!create_pipeline(want.empty() ? nullptr : want.c_str())) {
                PRISM_LOG_ERROR("dx11: pipeline rebuild failed; keeping current");
            }
        }
        if (!vs_ || !ps_) {
            return false;
        }

        const float clear4[4] = {clear.r, clear.g, clear.b, 1.0f};
        ctx_->OMSetRenderTargets(1, &rtv_, nullptr);
        ctx_->ClearRenderTargetView(rtv_, clear4);

        D3D11_VIEWPORT vp{};
        vp.Width = FLOAT(width_);
        vp.Height = FLOAT(height_);
        vp.MaxDepth = 1.0f;
        ctx_->RSSetViewports(1, &vp);

        // Constant buffer: transform + post-effect parameters.
        Params p{};
        p.scale[0] = 2.0f * scale / float(width_);
        p.scale[1] = -2.0f * scale / float(height_);
        p.translate[0] = -1.0f;
        p.translate[1] = 1.0f;
        p.effect[0] = float(list.post_effect_id);
        p.effect[1] = list.post_effect_strength;
        p.effect[2] = list.post_effect_time;
        p.effect[3] = 0.0f;
        p.resolution[0] = float(width_);
        p.resolution[1] = float(height_);
        p.resolution[2] = 0.0f;
        p.resolution[3] = 0.0f;
        D3D11_MAPPED_SUBRESOURCE m{};
        if (FAILED(ctx_->Map(cbuf_, 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) {
            return false;
        }
        std::memcpy(m.pData, &p, sizeof(p));
        ctx_->Unmap(cbuf_, 0);
        ctx_->VSSetConstantBuffers(0, 1, &cbuf_);
        ctx_->PSSetConstantBuffers(0, 1, &cbuf_);

        // Atlas texture (uploaded when it changes).
        if (atlas.rgba && atlas.width > 0 && atlas.height > 0) {
            if (atlas_w_ != atlas.width || atlas_h_ != atlas.height ||
                atlas_ptr_ != atlas.rgba) {
                if (atlas_srv_) {
                    atlas_srv_->Release();
                    atlas_srv_ = nullptr;
                }
                if (!create_atlas_srv(atlas)) {
                    return false;
                }
                atlas_w_ = atlas.width;
                atlas_h_ = atlas.height;
                atlas_ptr_ = atlas.rgba;
            }
        }

        // Stream vertex data (WRITE_DISCARD orphans; no GPU sync).
        D3D11_MAPPED_SUBRESOURCE mv{};
        if (SUCCEEDED(ctx_->Map(vbo_, 0, D3D11_MAP_WRITE_DISCARD, 0, &mv))) {
            std::memcpy(mv.pData, list.vertices.data(),
                        list.vertices.size() * sizeof(r::Vertex));
            ctx_->Unmap(vbo_, 0);
        }
        D3D11_MAPPED_SUBRESOURCE mi{};
        if (SUCCEEDED(ctx_->Map(ibo_, 0, D3D11_MAP_WRITE_DISCARD, 0, &mi))) {
            std::memcpy(mi.pData, list.indices.data(),
                        list.indices.size() * sizeof(uint16_t));
            ctx_->Unmap(ibo_, 0);
        }

        const UINT stride = sizeof(r::Vertex);
        const UINT offset = 0;
        ctx_->IASetInputLayout(layout_);
        ctx_->IASetVertexBuffers(0, 1, &vbo_, &stride, &offset);
        ctx_->IASetIndexBuffer(ibo_, DXGI_FORMAT_R16_UINT, 0);
        ctx_->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        ctx_->VSSetShader(vs_, nullptr, 0);
        ctx_->PSSetShader(ps_, nullptr, 0);
        ctx_->PSSetSamplers(0, 1, &samp_);
        ctx_->OMSetBlendState(blend_, nullptr, 0xffffffff);
        ctx_->OMSetDepthStencilState(depth_, 0);
        ctx_->RSSetState(raster_);

        ID3D11ShaderResourceView* white_view = white_srv_;
        ID3D11ShaderResourceView* atlas_view = atlas_srv_ ? atlas_srv_ : white_view;

        // State cache: adjacent batches often share texture + scissor.
        ID3D11ShaderResourceView* bound_srv = nullptr;
        bool has_scissor = false;
        int last_l = 0, last_t = 0, last_r = 0, last_b = 0;
        for (const r::DrawCmd& cmd : list.commands) {
            if (cmd.index_count == 0) {
                continue;
            }
            const int l = int(cmd.clip_rect.x * scale);
            const int t = int(cmd.clip_rect.y * scale);
            const int r = l + int(cmd.clip_rect.width * scale);
            const int b = t + int(cmd.clip_rect.height * scale);
            const int cl = l < 0 ? 0 : (l > width_ ? width_ : l);
            const int ct = t < 0 ? 0 : (t > height_ ? height_ : t);
            const int cr = r < 0 ? 0 : (r > width_ ? width_ : r);
            const int cb = b < 0 ? 0 : (b > height_ ? height_ : b);
            if (!has_scissor || cl != last_l || ct != last_t || cr != last_r ||
                cb != last_b) {
                D3D11_RECT rc{cl, ct, cr, cb};
                ctx_->RSSetScissorRects(1, &rc);
                last_l = cl;
                last_t = ct;
                last_r = cr;
                last_b = cb;
                has_scissor = true;
            }
            ID3D11ShaderResourceView* srv =
                cmd.texture_id == r::kTextureIdFontAtlas ? atlas_view : white_view;
            if (srv != bound_srv) {
                ctx_->PSSetShaderResources(0, 1, &srv);
                bound_srv = srv;
            }
            ctx_->DrawIndexed(cmd.index_count, cmd.index_offset, 0);
        }
        return true;
    }

    bool present() override {
        return swap_ && SUCCEEDED(swap_->Present(1, 0));
    }

    void close() {
        if (ctx_) {
            ctx_->ClearState();
            ctx_->Flush();
        }
        if (atlas_srv_) { atlas_srv_->Release(); atlas_srv_ = nullptr; }
        if (white_srv_) { white_srv_->Release(); white_srv_ = nullptr; }
        if (white_tex_) { white_tex_->Release(); white_tex_ = nullptr; }
        if (samp_) { samp_->Release(); samp_ = nullptr; }
        if (raster_) { raster_->Release(); raster_ = nullptr; }
        if (depth_) { depth_->Release(); depth_ = nullptr; }
        if (blend_) { blend_->Release(); blend_ = nullptr; }
        if (ibo_) { ibo_->Release(); ibo_ = nullptr; }
        if (vbo_) { vbo_->Release(); vbo_ = nullptr; }
        if (cbuf_) { cbuf_->Release(); cbuf_ = nullptr; }
        if (layout_) { layout_->Release(); layout_ = nullptr; }
        if (ps_) { ps_->Release(); ps_ = nullptr; }
        if (vs_) { vs_->Release(); vs_ = nullptr; }
        if (rtv_) { rtv_->Release(); rtv_ = nullptr; }
        if (swap_) { swap_->Release(); swap_ = nullptr; }
        if (ctx_) { ctx_->Release(); ctx_ = nullptr; }
        if (dev_) { dev_->Release(); dev_ = nullptr; }
    }

private:
    bool create_backbuffer() {
        ID3D11Texture2D* back = nullptr;
        if (FAILED(swap_->GetBuffer(0, __uuidof(ID3D11Texture2D),
                                    reinterpret_cast<void**>(&back)))) {
            return false;
        }
        const HRESULT hr = dev_->CreateRenderTargetView(back, nullptr, &rtv_);
        back->Release();
        return SUCCEEDED(hr);
    }

    bool create_pipeline(const char* custom) {
        if (compile_pipeline(custom)) {
            custom_src_ = custom ? custom : "";
            failed_custom_.clear();
            return true;
        }
        if (custom && *custom) {
            // A broken custom effect must never take the app down: keep the
            // current pipeline and fall back to the built-in shader.
            PRISM_LOG_ERROR("dx11: custom effect failed to compile; "
                            "using the built-in shader");
            failed_custom_ = custom;
            if (compile_pipeline(nullptr)) {
                custom_src_.clear();
                return true;
            }
        }
        return false;
    }

    bool compile_pipeline(const char* custom) {
        const std::string src = build_hlsl(custom);

        ID3DBlob* vsb = nullptr;
        ID3DBlob* err = nullptr;
        HRESULT hr = D3DCompile(src.data(), src.size(), "prism_vs", nullptr, nullptr,
                                "vs_main", "vs_4_0", D3DCOMPILE_OPTIMIZATION_LEVEL3, 0,
                                &vsb, &err);
        if (FAILED(hr)) {
            if (err) {
                PRISM_LOG_ERROR("dx11: vs compile: %s",
                                static_cast<const char*>(err->GetBufferPointer()));
                err->Release();
            }
            return false;
        }
        ID3DBlob* psb = nullptr;
        hr = D3DCompile(src.data(), src.size(), "prism_ps", nullptr, nullptr,
                        "ps_main", "ps_4_0", D3DCOMPILE_OPTIMIZATION_LEVEL3, 0,
                        &psb, &err);
        if (FAILED(hr)) {
            if (err) {
                PRISM_LOG_ERROR("dx11: ps compile: %s",
                                static_cast<const char*>(err->GetBufferPointer()));
                err->Release();
            }
            vsb->Release();
            return false;
        }

        // Replace the shaders/inputs (state objects stay).
        if (layout_) { layout_->Release(); layout_ = nullptr; }
        if (ps_) { ps_->Release(); ps_ = nullptr; }
        if (vs_) { vs_->Release(); vs_ = nullptr; }

        hr = dev_->CreateVertexShader(vsb->GetBufferPointer(), vsb->GetBufferSize(),
                                      nullptr, &vs_);
        if (FAILED(hr)) {
            vsb->Release();
            psb->Release();
            return false;
        }
        hr = dev_->CreatePixelShader(psb->GetBufferPointer(), psb->GetBufferSize(),
                                     nullptr, &ps_);
        psb->Release();
        if (FAILED(hr)) {
            vsb->Release();
            return false;
        }

        D3D11_INPUT_ELEMENT_DESC elems[3];
        std::memset(elems, 0, sizeof(elems));
        elems[0].SemanticName = "POS";
        elems[0].Format = DXGI_FORMAT_R32G32_FLOAT;
        elems[0].AlignedByteOffset = 0;
        elems[0].InputSlotClass = D3D11_INPUT_PER_VERTEX_DATA;
        elems[1].SemanticName = "TEX";
        elems[1].Format = DXGI_FORMAT_R32G32_FLOAT;
        elems[1].AlignedByteOffset = UINT(sizeof(float) * 2);
        elems[1].InputSlotClass = D3D11_INPUT_PER_VERTEX_DATA;
        elems[2].SemanticName = "COL";
        // Color::to_u32() is 0xRRGGBBAA; the byte read yields (a,b,g,r) —
        // the vertex shader swizzles back (keep in sync with other backends).
        elems[2].Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        elems[2].AlignedByteOffset = UINT(sizeof(float) * 4);
        elems[2].InputSlotClass = D3D11_INPUT_PER_VERTEX_DATA;

        hr = dev_->CreateInputLayout(elems, 3, vsb->GetBufferPointer(),
                                     vsb->GetBufferSize(), &layout_);
        vsb->Release();
        return SUCCEEDED(hr);
    }

    bool create_states() {
        D3D11_BLEND_DESC bd{};
        bd.RenderTarget[0].BlendEnable = TRUE;
        bd.RenderTarget[0].SrcBlend = D3D11_BLEND_SRC_ALPHA;
        bd.RenderTarget[0].DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
        bd.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
        bd.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ONE;
        bd.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA;
        bd.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
        bd.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
        if (FAILED(dev_->CreateBlendState(&bd, &blend_))) {
            return false;
        }

        D3D11_DEPTH_STENCIL_DESC dd{};
        dd.DepthEnable = FALSE;
        dd.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ALL;
        dd.DepthFunc = D3D11_COMPARISON_ALWAYS;
        dd.StencilEnable = FALSE;
        if (FAILED(dev_->CreateDepthStencilState(&dd, &depth_))) {
            return false;
        }

        D3D11_RASTERIZER_DESC rd{};
        rd.FillMode = D3D11_FILL_SOLID;
        rd.CullMode = D3D11_CULL_NONE;
        rd.ScissorEnable = TRUE;
        rd.DepthClipEnable = TRUE;
        if (FAILED(dev_->CreateRasterizerState(&rd, &raster_))) {
            return false;
        }

        D3D11_SAMPLER_DESC sd{};
        sd.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
        sd.AddressU = D3D11_TEXTURE_ADDRESS_CLAMP;
        sd.AddressV = D3D11_TEXTURE_ADDRESS_CLAMP;
        sd.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
        sd.MaxLOD = D3D11_FLOAT32_MAX;
        return SUCCEEDED(dev_->CreateSamplerState(&sd, &samp_));
    }

    bool create_white() {
        D3D11_TEXTURE2D_DESC td{};
        td.Width = 1;
        td.Height = 1;
        td.MipLevels = 1;
        td.ArraySize = 1;
        td.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        td.SampleDesc.Count = 1;
        td.Usage = D3D11_USAGE_IMMUTABLE;
        td.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        const uint8_t px[4] = {255, 255, 255, 255};
        D3D11_SUBRESOURCE_DATA init{};
        init.pSysMem = px;
        init.SysMemPitch = 4;
        if (FAILED(dev_->CreateTexture2D(&td, &init, &white_tex_))) {
            return false;
        }
        return SUCCEEDED(dev_->CreateShaderResourceView(white_tex_, nullptr,
                                                        &white_srv_));
    }

    bool create_atlas_srv(const AtlasTexture& atlas) {
        D3D11_TEXTURE2D_DESC td{};
        td.Width = UINT(atlas.width);
        td.Height = UINT(atlas.height);
        td.MipLevels = 1;
        td.ArraySize = 1;
        td.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        td.SampleDesc.Count = 1;
        td.Usage = D3D11_USAGE_IMMUTABLE;
        td.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        D3D11_SUBRESOURCE_DATA init{};
        init.pSysMem = atlas.rgba;
        init.SysMemPitch = UINT(atlas.width * 4);
        ID3D11Texture2D* tex = nullptr;
        if (FAILED(dev_->CreateTexture2D(&td, &init, &tex))) {
            return false;
        }
        const HRESULT hr = dev_->CreateShaderResourceView(tex, nullptr, &atlas_srv_);
        tex->Release();
        return SUCCEEDED(hr);
    }

    bool create_buffers() {
        D3D11_BUFFER_DESC bd{};
        bd.ByteWidth = 48;
        bd.Usage = D3D11_USAGE_DYNAMIC;
        bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
        bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        if (FAILED(dev_->CreateBuffer(&bd, nullptr, &cbuf_))) {
            return false;
        }

        D3D11_BUFFER_DESC vd{};
        vd.ByteWidth = 64 * 1024 * sizeof(r::Vertex);
        vd.Usage = D3D11_USAGE_DYNAMIC;
        vd.BindFlags = D3D11_BIND_VERTEX_BUFFER;
        vd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        if (FAILED(dev_->CreateBuffer(&vd, nullptr, &vbo_))) {
            return false;
        }

        D3D11_BUFFER_DESC id{};
        id.ByteWidth = 128 * 1024 * sizeof(uint16_t);
        id.Usage = D3D11_USAGE_DYNAMIC;
        id.BindFlags = D3D11_BIND_INDEX_BUFFER;
        id.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        return SUCCEEDED(dev_->CreateBuffer(&id, nullptr, &ibo_));
    }

    HWND hwnd_ = nullptr;
    ID3D11Device* dev_ = nullptr;
    ID3D11DeviceContext* ctx_ = nullptr;
    IDXGISwapChain* swap_ = nullptr;
    ID3D11RenderTargetView* rtv_ = nullptr;
    ID3D11VertexShader* vs_ = nullptr;
    ID3D11PixelShader* ps_ = nullptr;
    ID3D11InputLayout* layout_ = nullptr;
    ID3D11Buffer* cbuf_ = nullptr;
    ID3D11Buffer* vbo_ = nullptr;
    ID3D11Buffer* ibo_ = nullptr;
    ID3D11BlendState* blend_ = nullptr;
    ID3D11DepthStencilState* depth_ = nullptr;
    ID3D11RasterizerState* raster_ = nullptr;
    ID3D11SamplerState* samp_ = nullptr;
    ID3D11Texture2D* white_tex_ = nullptr;
    ID3D11ShaderResourceView* white_srv_ = nullptr;
    ID3D11ShaderResourceView* atlas_srv_ = nullptr;
    int atlas_w_ = 0, atlas_h_ = 0;
    const uint8_t* atlas_ptr_ = nullptr;
    std::string custom_src_;
    std::string failed_custom_; // known-bad source: compile once, then skip
    int width_ = 1, height_ = 1;
};

} // namespace

std::unique_ptr<Device> create_device_dx11(void* native_display, void* native_window,
                                           int width, int height) {
    (void)native_display;
    if (!native_window) {
        return nullptr;
    }
    auto dev = std::make_unique<Dx11Device>();
    if (!dev->initialize(native_window, width, height)) {
        return nullptr;
    }
    return dev;
}

} // namespace prism::gpu

#else // !_WIN32

#include <memory>
#include "engine/rendering/gpu_backend.h"

namespace prism::gpu {
std::unique_ptr<Device> create_device_dx11(void*, void*, int, int) {
    return nullptr; // Direct3D 11 is Windows-only.
}
} // namespace prism::gpu

#endif
