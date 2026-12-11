// engine/rendering/rasterizer.cpp — see rasterizer.h.
//
// Algorithm: per draw command, every triangle stamps its per-sample colors
// into a 4-sample rotated-grid accumulation buffer (later paint order wins
// per sample — a painter's algorithm at sample granularity), then pixels are
// composited once.  This yields gap-free seams between adjacent triangles,
// correct layering for overlapping primitives and 4-sample anti-aliasing.
#include "backends/software/rasterizer.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace prism::sw {
namespace {

// Rotated-grid subsample offsets (4 samples/pixel).
constexpr float kSampleX[4] = {0.375f, 0.875f, 0.125f, 0.625f};
constexpr float kSampleY[4] = {0.125f, 0.375f, 0.625f, 0.875f};

struct TexRef {
    const uint8_t* pixels = nullptr;
    int width = 0;
    int height = 0;

    void sample(float u, float v, float out[4]) const {
        out[0] = out[1] = out[2] = 1.0f;
        out[3] = 1.0f;
        if (!pixels || width <= 0 || height <= 0) {
            return;
        }
        const float x = clamp(u, 0.0f, 1.0f) * float(width) - 0.5f;
        const float y = clamp(v, 0.0f, 1.0f) * float(height) - 0.5f;
        const int x0 = int(std::floor(x));
        const int y0 = int(std::floor(y));
        const float fx = x - float(x0);
        const float fy = y - float(y0);
        const auto fetch = [&](int px, int py, int ch) -> float {
            px = clamp(px, 0, width - 1);
            py = clamp(py, 0, height - 1);
            return float(pixels[(size_t(py) * size_t(width) + size_t(px)) * 4 + size_t(ch)]) /
                   255.0f;
        };
        for (int ch = 0; ch < 4; ++ch) {
            const float a = fetch(x0, y0, ch), b = fetch(x0 + 1, y0, ch);
            const float c = fetch(x0, y0 + 1, ch), d = fetch(x0 + 1, y0 + 1, ch);
            out[ch] = lerp(lerp(a, b, fx), lerp(c, d, fx), fy);
        }
    }
};

inline void blend_pixel(uint8_t* dst, const float src[4], float coverage) {
    const float src_a = src[3] * coverage;
    if (src_a <= 0.0f) {
        return;
    }
    if (src_a >= 1.0f) {
        // Fully opaque: direct store, no divisions (the common UI case).
        dst[0] = uint8_t(clamp(src[0], 0.0f, 1.0f) * 255.0f + 0.5f);
        dst[1] = uint8_t(clamp(src[1], 0.0f, 1.0f) * 255.0f + 0.5f);
        dst[2] = uint8_t(clamp(src[2], 0.0f, 1.0f) * 255.0f + 0.5f);
        dst[3] = 255;
        return;
    }
    const float dst_r = float(dst[0]) / 255.0f;
    const float dst_g = float(dst[1]) / 255.0f;
    const float dst_b = float(dst[2]) / 255.0f;
    const float dst_a = float(dst[3]) / 255.0f;
    const float out_a = src_a + dst_a * (1.0f - src_a);
    const float inv = out_a > 0.0f ? 1.0f / out_a : 0.0f;
    dst[0] = uint8_t(clamp((src[0] * src_a + dst_r * dst_a * (1.0f - src_a)) * inv, 0.0f, 1.0f) *
                     255.0f + 0.5f);
    dst[1] = uint8_t(clamp((src[1] * src_a + dst_g * dst_a * (1.0f - src_a)) * inv, 0.0f, 1.0f) *
                     255.0f + 0.5f);
    dst[2] = uint8_t(clamp((src[2] * src_a + dst_b * dst_a * (1.0f - src_a)) * inv, 0.0f, 1.0f) *
                     255.0f + 0.5f);
    dst[3] = uint8_t(clamp(out_a, 0.0f, 1.0f) * 255.0f + 0.5f);
}

// Per-command accumulation buffer: 4 RGBA8 sample slots per pixel + bitmask.
struct AccumBuffer {
    std::vector<uint32_t> slots; // 4 per pixel, packed 0xRRGGBBAA
    std::vector<uint8_t> mask;   // bit i = sample i set
    int x0 = 0, y0 = 0, x1 = 0, y1 = 0; // inclusive-exclusive pixel bounds

    void reset(int bx0, int by0, int bx1, int by1) {
        x0 = bx0; y0 = by0; x1 = bx1; y1 = by1;
        const size_t pixels = size_t(std::max(0, x1 - x0)) * size_t(std::max(0, y1 - y0));
        if (slots.size() < pixels * 4) {
            slots.assign(pixels * 4, 0);
        }
        if (mask.size() < pixels) {
            mask.assign(pixels, 0);
        }
        std::memset(mask.data(), 0, pixels);
    }
};

void stamp_triangle(const r::Vertex& v0, const r::Vertex& v1, const r::Vertex& v2,
                    const TexRef& tex, bool textured, const Rect& scissor,
                    AccumBuffer& accum) {
    const float min_x_f = std::min({v0.x, v1.x, v2.x});
    const float min_y_f = std::min({v0.y, v1.y, v2.y});
    const float max_x_f = std::max({v0.x, v1.x, v2.x});
    const float max_y_f = std::max({v0.y, v1.y, v2.y});

    const int x0 = std::max(int(std::floor(min_x_f)), int(std::floor(scissor.x)));
    const int y0 = std::max(int(std::floor(min_y_f)), int(std::floor(scissor.y)));
    const int x1 = std::min(int(std::ceil(max_x_f)), int(std::ceil(scissor.x + scissor.width)));
    const int y1 = std::min(int(std::ceil(max_y_f)), int(std::ceil(scissor.y + scissor.height)));
    if (x0 >= x1 || y0 >= y1) {
        return;
    }

    const float area = (v1.x - v0.x) * (v2.y - v0.y) - (v1.y - v0.y) * (v2.x - v0.x);
    if (std::fabs(area) < 1e-6f) {
        return;
    }
    const float inv_area = 1.0f / area;

    // Fast path: solid, untextured triangle (the common UI fill) - every
    // sample is the same packed color, so skip per-sample interpolation.
    const bool uniform =
        !textured && v0.rgba == v1.rgba && v1.rgba == v2.rgba && (v0.rgba & 0xFFu) == 0xFFu;
    const uint32_t uniform_packed = v0.rgba;

    auto shade = [&](float w0, float w1, float w2) -> uint32_t {
        const float u = v0.u * w0 + v1.u * w1 + v2.u * w2;
        const float v = v0.v * w0 + v1.v * w1 + v2.v * w2;
        float texel[4] = {1.0f, 1.0f, 1.0f, 1.0f};
        if (textured) {
            tex.sample(u, v, texel);
        }
        const float vc_r =
            (float((v0.rgba >> 24) & 0xFFu) * w0 + float((v1.rgba >> 24) & 0xFFu) * w1 +
             float((v2.rgba >> 24) & 0xFFu) * w2) / 255.0f;
        const float vc_g =
            (float((v0.rgba >> 16) & 0xFFu) * w0 + float((v1.rgba >> 16) & 0xFFu) * w1 +
             float((v2.rgba >> 16) & 0xFFu) * w2) / 255.0f;
        const float vc_b =
            (float((v0.rgba >> 8) & 0xFFu) * w0 + float((v1.rgba >> 8) & 0xFFu) * w1 +
             float((v2.rgba >> 8) & 0xFFu) * w2) / 255.0f;
        const float vc_a =
            (float(v0.rgba & 0xFFu) * w0 + float(v1.rgba & 0xFFu) * w1 +
             float(v2.rgba & 0xFFu) * w2) / 255.0f;

        return (uint32_t(clamp(vc_r * texel[0], 0.0f, 1.0f) * 255.0f + 0.5f) << 24) |
               (uint32_t(clamp(vc_g * texel[1], 0.0f, 1.0f) * 255.0f + 0.5f) << 16) |
               (uint32_t(clamp(vc_b * texel[2], 0.0f, 1.0f) * 255.0f + 0.5f) << 8) |
               uint32_t(clamp(vc_a * texel[3], 0.0f, 1.0f) * 255.0f + 0.5f);
    };

    // Incremental barycentric walk: the edge functions are affine, so each
    // step costs two adds per sample instead of re-evaluating the cross
    // products.  Values are re-based every row to bound FP drift.
    const float dw0x = (v1.y - v2.y) * inv_area;
    const float dw0y = (v2.x - v1.x) * inv_area;
    const float dw1x = (v2.y - v0.y) * inv_area;
    const float dw1y = (v0.x - v2.x) * inv_area;
    const int px_begin = std::max(x0, accum.x0);
    const int px_end = std::min(x1, accum.x1);
    const int py_begin = std::max(y0, accum.y0);
    const int py_end = std::min(y1, accum.y1);

    float w0_row[4], w1_row[4], w0c_row, w1c_row;
    for (int s = 0; s < 4; ++s) {
        const float sx = float(px_begin) + kSampleX[s];
        const float sy = float(py_begin) + kSampleY[s];
        w0_row[s] = ((v1.x - sx) * (v2.y - sy) - (v1.y - sy) * (v2.x - sx)) * inv_area;
        w1_row[s] = ((v2.x - sx) * (v0.y - sy) - (v2.y - sy) * (v0.x - sx)) * inv_area;
    }
    {
        const float sx = float(px_begin) + 0.5f;
        const float sy = float(py_begin) + 0.5f;
        w0c_row = ((v1.x - sx) * (v2.y - sy) - (v1.y - sy) * (v2.x - sx)) * inv_area;
        w1c_row = ((v2.x - sx) * (v0.y - sy) - (v2.y - sy) * (v0.x - sx)) * inv_area;
    }
    // Samples lie within 0.5px of the pixel center along each axis, so a
    // center barycentric this far from every edge guarantees all four
    // samples land inside (conservative interior test).
    const float tol0 = 0.5f * (std::fabs(dw0x) + std::fabs(dw0y));
    const float tol1 = 0.5f * (std::fabs(dw1x) + std::fabs(dw1y));
    const float tol2 = tol0 + tol1;

    for (int py = py_begin; py < py_end; ++py) {
        const size_t row = size_t(py - accum.y0) * size_t(accum.x1 - accum.x0);
        float w0s[4], w1s[4];
        for (int s = 0; s < 4; ++s) {
            w0s[s] = w0_row[s];
            w1s[s] = w1_row[s];
        }
        float w0c = w0c_row, w1c = w1c_row;
        for (int px = px_begin; px < px_end; ++px) {
            const size_t pixel_index = row + size_t(px - accum.x0);
            const float w2c = 1.0f - w0c - w1c;
            if (w0c - tol0 >= 0.0f && w1c - tol1 >= 0.0f && w2c - tol2 >= 0.0f) {
                // Fully interior: one evaluation fills all four samples.
                const uint32_t packed = uniform ? uniform_packed : shade(w0c, w1c, w2c);
                accum.slots[pixel_index * 4 + 0] = packed;
                accum.slots[pixel_index * 4 + 1] = packed;
                accum.slots[pixel_index * 4 + 2] = packed;
                accum.slots[pixel_index * 4 + 3] = packed;
                accum.mask[pixel_index] = uint8_t(accum.mask[pixel_index] | 0x0Fu);
            } else {
                for (int s = 0; s < 4; ++s) {
                    const float w0 = w0s[s];
                    const float w1 = w1s[s];
                    const float w2 = 1.0f - w0 - w1;
                    if (w0 >= 0.0f && w1 >= 0.0f && w2 >= 0.0f) {
                        accum.slots[pixel_index * 4 + size_t(s)] =
                            uniform ? uniform_packed : shade(w0, w1, w2);
                        accum.mask[pixel_index] =
                            uint8_t(accum.mask[pixel_index] | (1u << s));
                    }
                }
            }
            for (int s = 0; s < 4; ++s) {
                w0s[s] += dw0x;
                w1s[s] += dw1x;
            }
            w0c += dw0x;
            w1c += dw1x;
        }
        for (int s = 0; s < 4; ++s) {
            w0_row[s] += dw0y;
            w1_row[s] += dw1y;
        }
        w0c_row += dw0y;
        w1c_row += dw1y;
    }
}

void composite(const AccumBuffer& accum, const RenderTarget& target) {
    const int stride = target.stride > 0 ? target.stride : target.width * 4;
    for (int py = accum.y0; py < accum.y1; ++py) {
        uint8_t* row = target.rgba + size_t(py) * size_t(stride);
        const size_t acc_row = size_t(py - accum.y0) * size_t(accum.x1 - accum.x0);
        for (int px = accum.x0; px < accum.x1; ++px) {
            const size_t pixel_index = acc_row + size_t(px - accum.x0);
            const uint8_t m = accum.mask[pixel_index];
            if (!m) {
                continue;
            }
            int hits = 0;
            uint32_t r = 0, g = 0, b = 0, a = 0;
            for (int s = 0; s < 4; ++s) {
                if (m & (1u << s)) {
                    const uint32_t packed = accum.slots[pixel_index * 4 + size_t(s)];
                    r += (packed >> 24) & 0xFFu;
                    g += (packed >> 16) & 0xFFu;
                    b += (packed >> 8) & 0xFFu;
                    a += packed & 0xFFu;
                    ++hits;
                }
            }
            const float inv = hits == 4 ? 0.25f : 1.0f / float(hits);
            const float src[4] = {float(r) * inv / 255.0f, float(g) * inv / 255.0f,
                                  float(b) * inv / 255.0f, float(a) * inv / 255.0f};
            blend_pixel(row + size_t(px) * 4, src, float(hits) * 0.25f);
        }
    }
}

} // namespace

void render(const r::DrawList& list, const uint8_t* atlas_rgba, int atlas_width,
            int atlas_height, const RenderTarget& target, Color clear_color, float scale) {
    if (!target.rgba || target.width <= 0 || target.height <= 0) {
        return;
    }
    if (scale <= 0.0f) {
        scale = 1.0f;
    }
    const int stride = target.stride > 0 ? target.stride : target.width * 4;

    // Clear (opaque window background) with 32-bit stores.
    const uint32_t cc = clear_color.to_u32();
    uint32_t clear_px = 0;
    {
        const uint8_t clear_bytes[4] = {uint8_t(cc >> 24), uint8_t(cc >> 16),
                                        uint8_t(cc >> 8), uint8_t(cc)};
        std::memcpy(&clear_px, clear_bytes, 4); // memory-order RGBA on any endianness
    }
    for (int y = 0; y < target.height; ++y) {
        uint32_t* row = reinterpret_cast<uint32_t*>(target.rgba + size_t(y) * size_t(stride));
        std::fill(row, row + target.width, clear_px);
    }

    const TexRef atlas_tex{atlas_rgba, atlas_width, atlas_height};
    const Rect frame{0.0f, 0.0f, float(target.width), float(target.height)};
    AccumBuffer accum;

    for (const r::DrawCmd& cmd : list.commands) {
        const Rect clip_scaled{cmd.clip_rect.x * scale, cmd.clip_rect.y * scale,
                               cmd.clip_rect.width * scale, cmd.clip_rect.height * scale};
        const Rect scissor = clip_scaled.intersect(frame);
        if (scissor.empty() || cmd.index_count == 0) {
            continue;
        }
        accum.reset(int(std::floor(scissor.x)), int(std::floor(scissor.y)),
                    int(std::ceil(scissor.x + scissor.width)),
                    int(std::ceil(scissor.y + scissor.height)));
        const bool textured = cmd.texture_id == r::kTextureIdFontAtlas && atlas_rgba;
        const TexRef tex = textured ? atlas_tex : TexRef{};
        for (uint32_t i = 0; i + 3 <= cmd.index_count; i += 3) {
            const uint32_t base = cmd.index_offset + i;
            if (base + 2 >= uint32_t(list.indices.size())) {
                break;
            }
            const r::Vertex& a0 = list.vertices[list.indices[base + 0]];
            const r::Vertex& a1 = list.vertices[list.indices[base + 1]];
            const r::Vertex& a2 = list.vertices[list.indices[base + 2]];
            if (scale == 1.0f) {
                stamp_triangle(a0, a1, a2, tex, textured, scissor, accum);
            } else {
                const r::Vertex s0{a0.x * scale, a0.y * scale, a0.u, a0.v, a0.rgba};
                const r::Vertex s1{a1.x * scale, a1.y * scale, a1.u, a1.v, a1.rgba};
                const r::Vertex s2{a2.x * scale, a2.y * scale, a2.u, a2.v, a2.rgba};
                stamp_triangle(s0, s1, s2, tex, textured, scissor, accum);
            }
        }
        composite(accum, target);
    }
}

} // namespace prism::sw
